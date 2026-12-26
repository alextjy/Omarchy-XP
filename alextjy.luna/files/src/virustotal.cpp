#include "language.h"
#include "k1_widgets.h"
#include "virustotal.h"
#include "control.h"
#include <QEventLoop>
#include <QJsonArray>

#include <QCryptographicHash>
#include <QDBusUnixFileDescriptor>
#include <QDirListing>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMultiMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ClamAV {
namespace {
const QString api = "https://www.virustotal.com/api/v3/";
constexpr qint64 MiB = 1024 * 1024;

QStringList newestFiles(const QString &folder) {
    if (folder.isEmpty())
        return {};
    QMultiMap<QDateTime, QString> files;
    using Flag = QDirListing::IteratorFlag;
    for (const auto &entry : QDirListing(folder, Flag::FilesOnly)) {
        const auto info = entry.fileInfo();
        if (info.isSymLink() || !info.isReadable())
            continue;
        const auto created = info.birthTime();
        files.insert(created.isValid() ? created : info.lastModified(), info.filePath());
        if (files.size() > 15)
            files.erase(files.begin());
    }
    QStringList paths = files.values();
    std::reverse(paths.begin(), paths.end());
    return paths;
}

struct Sample {
    QString error, digest;
    qint64 size = 0;
    QDBusUnixFileDescriptor snapshot;
};

QString readSample(Sample &sample, const QString &path, const Detection &item, bool upload,
                   const QPromise<Sample> &job) {
    const auto invalid = QObject::tr("Select a readable, regular file without symbolic links.");
    if (!QDir::isAbsolutePath(path) || path.contains(QChar::Null) || path.contains('\n') ||
        path.contains('\r') || QFileInfo(path).canonicalFilePath() != path)
        return invalid;
    QDBusUnixFileDescriptor fd;
    fd.giveFileDescriptor(::open(QFile::encodeName(path), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
    QFile input;
    struct stat before{};
    if (!fd.isValid() || ::fstat(fd.fileDescriptor(), &before) || !S_ISREG(before.st_mode) ||
        !input.open(fd.fileDescriptor(), QIODevice::ReadOnly))
        return invalid;
    sample.size = before.st_size;
    if (upload && sample.size > 650 * MiB)
        return QObject::tr("Files over 650 MB can only be checked by SHA-256.");
    if (!item.threat.isEmpty()) {
        if (before.st_uid != getuid() || before.st_nlink != 1)
            return invalid;
        if (path == item.path && !confirmDetection(item, [&job] { return job.isCanceled(); }))
            return QObject::tr("The detection could not be confirmed on this file. Scan it again.");
    }

    // The upload must contain exactly the bytes whose digest the user approves.
    QFile copy;
    const auto failed = QObject::tr("Could not prepare the file for upload.");
    if (upload) {
        sample.snapshot.giveFileDescriptor(::memfd_create("clamav-upload", MFD_CLOEXEC));
        if (!sample.snapshot.isValid() || !copy.open(sample.snapshot.fileDescriptor(), QIODevice::WriteOnly))
            return failed;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(256 * 1024, Qt::Uninitialized);
    qint64 remaining = sample.size;
    while (remaining > 0 && !job.isCanceled()) {
        const auto n = input.read(buffer.data(), qMin<qint64>(remaining, buffer.size()));
        if (n <= 0)
            return invalid;
        hash.addData(QByteArrayView(buffer.constData(), n));
        if (upload && copy.write(buffer.constData(), n) != n)
            return failed;
        remaining -= n;
    }
    if (job.isCanceled())
        return {};
    if (upload && (!copy.flush() || !copy.seek(0)))
        return failed;
    struct stat after{};
    if (::lstat(QFile::encodeName(path), &after) || after.st_dev != before.st_dev ||
        after.st_ino != before.st_ino || after.st_ctim.tv_sec != before.st_ctim.tv_sec ||
        after.st_ctim.tv_nsec != before.st_ctim.tv_nsec)
        return QObject::tr("The file changed. Scan it again.");
    sample.digest = hash.result().toHex();
    return {};
}

QString requestError(int code, bool lookup) {
    if (code == 404 && lookup)
        return QObject::tr("No report for this SHA-256. You can upload the file for analysis.");
    if (code == 401 || code == 403)
        return QObject::tr("Check your VirusTotal API key and permissions.");
    if (code == 429)
        return QObject::tr("VirusTotal request limit reached. Try again later.");
    if (!code)
        return QObject::tr("Could not connect to VirusTotal. Check your connection and try again.");
    return QObject::tr("VirusTotal request failed (HTTP %1).").arg(code);
}
}

static bool trustedUpload(const QUrl &url) {
    return url.isValid() && url.scheme() == "https" && url.host() == "www.virustotal.com" &&
           url.userInfo().isEmpty() && url.port(443) == 443 && !url.path().isEmpty();
}

static bool attachSample(QHttpMultiPart *form, Sample &sample) {
    auto *body = new QFile(form);
    const int fd = sample.snapshot.takeFileDescriptor();
    if (!body->open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    QHttpPart part;
    part.setHeader(QNetworkRequest::ContentDispositionHeader, "form-data; name=\"file\"; filename=\"sample\"");
    part.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
    part.setBodyDevice(body);
    form->append(part);
    return true;
}

QJsonObject virusControl(const QString &operation, const QJsonObject &args) {
    const auto path = args.value("path").toString();
    if (operation == "virustotal.recent")
        return {{"files", QJsonArray::fromStringList(newestFiles(path))}};
    const auto digest = args.value("sha256").toString();
    const bool upload = operation == "virustotal.upload";
    Sample sample;
    if (operation == "virustotal.hash" || upload) {
        QPromise<Sample> job;
        job.start();
        const auto error = readSample(sample, path, {}, upload, job);
        job.finish();
        if (!error.isEmpty()) return {{"error", "invalid"}, {"detail", error}};
        if (!upload) return {{"sha256", sample.digest}, {"size", sample.size}};
        if (sample.digest != digest) return {{"error", "conflict"}};
    }
    const bool report = operation == "virustotal.report";
    const auto id = args.value("id").toString();
    if (report) {
        if (!QRegularExpression(R"(^[A-Za-z0-9_-]{1,512}\z)").match(id).hasMatch()) return {{"error", "invalid"}};
    } else if (!args.value("confirm").toBool() || !QRegularExpression(R"(^[a-f0-9]{64}\z)").match(digest).hasMatch())
        return {{"error", "invalid"}};
    const auto key = qgetenv("VT_API_KEY").trimmed();
    if (key.isEmpty() || key.contains('\n') || key.contains('\r')) return {{"error", "permission"}};
    QNetworkAccessManager manager;
    auto request = [&](const QUrl &url, QHttpMultiPart *form = nullptr) -> QJsonObject {
        QNetworkRequest req(url);
        req.setRawHeader("x-apikey", key);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(60000);
        auto *reply = form ? manager.post(req, form) : manager.get(req);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (!reply->isFinished()) loop.exec();
        const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() || code < 200 || code >= 300)
            return {{"error", "failed"}, {"detail", requestError(code, !upload && !report)}};
        const auto response = QJsonDocument::fromJson(reply->readAll()).object();
        return response.contains("data") ? response : QJsonObject{{"error", "version"}};
    };
    QJsonObject response;
    if (upload) {
        QUrl url(api + "files");
        if (sample.size > 32 * MiB) {
            const auto result = request(QUrl(api + "files/upload_url"));
            if (result.contains("error")) return result;
            url = QUrl(result.value("data").toString(), QUrl::StrictMode);
            if (!trustedUpload(url)) return {{"error", "version"}};
        }
        QHttpMultiPart form(QHttpMultiPart::FormDataType);
        if (!attachSample(&form, sample)) return {{"error", "failed"}};
        response = request(url, &form);
    } else {
        response = request(QUrl(api + (report ? "analyses/" + id : "files/" + digest)));
    }
    if (response.contains("error")) return response;
    const auto data = response.value("data").toObject();
    const auto resultId = data.value("id").toString();
    if (resultId.isEmpty() || (!upload && resultId != (report ? id : digest))) return {{"error", "version"}};
    const auto attributes = data.value("attributes").toObject();
    const auto prefix = report || upload ? QString() : QString("last_analysis_");
    return {{"id", resultId}, {"status", attributes.value("status")}, {"stats", attributes.value(prefix + "stats")},
            {"results", attributes.value(prefix + "results")}};
}

VirusTotal::VirusTotal(QNetworkAccessManager *manager)
    : network(manager ? manager : new QNetworkAccessManager(this)) {
    auto *body = new QVBoxLayout(this);
    body->setSpacing(K1::group);
    auto *inputs = new QGridLayout;
    inputs->setSpacing(K1::gap);
    inputs->setColumnStretch(1, 1);
    key = new QLineEdit;
    key->setAccessibleName(tr("API key"));
    key->setEchoMode(QLineEdit::Password);
    key->setClearButtonEnabled(true);
    key->setPlaceholderText(tr("VirusTotal API key for this session"));
    key->setMaxLength(256);
    inputs->addWidget(new QLabel(tr("API key")), 0, 0);
    inputs->addWidget(key, 0, 1, 1, 3);
    file = new QLineEdit;
    file->setAccessibleName(tr("File"));
    file->setPlaceholderText(tr("Enter an absolute path or choose a file"));
    browse = new QPushButton(tr("Browse…"));
    recent = new QPushButton(tr("New files"));
    inputs->addWidget(new QLabel(tr("File")), 1, 0);
    inputs->addWidget(file, 1, 1);
    inputs->addWidget(browse, 1, 2);
    inputs->addWidget(recent, 1, 3);
    body->addLayout(inputs);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(K1::gap);
    lookup = new QPushButton(tr("Look up SHA-256…"));
    upload = new QPushButton(tr("Upload and scan…"));
    cancel = new QPushButton(tr("Cancel"));
    resume = new QPushButton(tr("Check analysis"));
    actions->addWidget(lookup);
    actions->addWidget(upload);
    actions->addWidget(resume);
    actions->addStretch();
    actions->addWidget(cancel);
    body->addLayout(actions);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    body->addWidget(status);
    details = new QPlainTextEdit;
    details->setAccessibleName(tr("Engine results will appear here."));
    details->setReadOnly(true);
    details->setFont(K1::monoFont());
    details->setPlaceholderText(tr("Engine results will appear here."));
    body->addWidget(details, 1);
    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(K1::gap);
    auto *notice = new QLabel(tr("VirusTotal may share submissions with its community and partners."));
    notice->setWordWrap(true);
    bottom->addWidget(notice, 1);
    agent = new QPushButton(tr("Ask Agent…"));
    bottom->addWidget(agent);
    body->addLayout(bottom);

    timer.setSingleShot(true);
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(20000);
    connect(&timer, &QTimer::timeout, this, &VirusTotal::poll);
    connect(resume, &QPushButton::clicked, this, [this] {
        polls = 0;
        poll();
    });
    connect(key, &QLineEdit::textChanged, this, &VirusTotal::controls);
    connect(file, &QLineEdit::textEdited, this, [this](const QString &path) { setFile(path); });
    connect(browse, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, tr("Single file"), {}, {},
                                                       nullptr, QFileDialog::DontResolveSymlinks);
        if (!path.isEmpty())
            setFile(path);
    });
    auto *menu = new QMenu(recent);
    recent->setMenu(menu);
    auto *list = new QFutureWatcher<QStringList>(menu);
    folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    connect(menu, &QMenu::aboutToShow, this, [this, menu, list] {
        menu->clear();
        menu->addAction(tr("Choose folder…"), this, [this] {
            const auto selected = QFileDialog::getExistingDirectory(this, tr("Custom folder"), folder);
            if (!selected.isEmpty()) {
                folder = selected;
                QTimer::singleShot(0, recent, &QPushButton::showMenu);
            }
        });
        menu->addSeparator();
        menu->addAction(fontMetrics().elidedText(folder, Qt::ElideMiddle, 390).replace("&", "&&"))->setEnabled(false);
        menu->addAction(tr("Loading…"))->setEnabled(false);
        list->setFuture(QtConcurrent::run(newestFiles, folder));
    });
    connect(list, &QFutureWatcherBase::finished, this, [this, list, menu] {
        delete menu->actions().last();
        const auto paths = list->result();
        if (paths.isEmpty())
            menu->addAction(tr("No files in this folder."))->setEnabled(false);
        for (const auto &path : paths) {
            auto name = fontMetrics().elidedText(QFileInfo(path).fileName(), Qt::ElideMiddle, 390);
            menu->addAction(name.replace("&", "&&"), this, [this, path] { setFile(path); });
        }
    });
    connect(lookup, &QPushButton::clicked, this, [this] { prepare(false); });
    connect(upload, &QPushButton::clicked, this, [this] { prepare(true); });
    connect(cancel, &QPushButton::clicked, this, &VirusTotal::stop);
    connect(agent, &QPushButton::clicked, this, [this] { askAgent(this, report); });
    setFile({});
}

VirusTotal::~VirusTotal() {
    stop();
}

void VirusTotal::setFile(const QString &path, const Detection &item) {
    if (busy()) {
        QMessageBox::information(this, "VirusTotal", tr("Cancel the current check before selecting another file."));
        return;
    }
    if (file->text() != path)
        file->setText(path);
    detection = item;
    analysis.clear();
    report = {};
    details->clear();
    QString message = tr("Look up an existing report by hash or upload a file for a new scan.");
    if (!item.threat.isEmpty()) {
        message = (path == item.path ? tr("Threat") : tr("Quarantine")) + " · " + item.threat;
        if (path != item.path)
            details->setPlainText(item.path);
    }
    finish(message);
}

void VirusTotal::controls() {
    const bool idle = !busy();
    key->setEnabled(idle);
    file->setEnabled(idle);
    browse->setEnabled(idle);
    recent->setEnabled(idle);
    cancel->setEnabled(!idle);
    const bool ready = idle && !key->text().trimmed().isEmpty() && !file->text().isEmpty();
    lookup->setEnabled(ready);
    upload->setEnabled(ready);
    resume->setVisible(!analysis.isEmpty() && idle);
    resume->setEnabled(ready);
    agent->setEnabled(idle && !report.isEmpty());
}

void VirusTotal::stop() {
    timer.stop();
    if (auto *job = std::exchange(preparing, nullptr))
        job->cancel();
    if (auto *pending = std::exchange(reply, nullptr)) {
        pending->disconnect(this);
        pending->abort();
        pending->deleteLater();
    }
    finish(tr("Check cancelled."));
}

void VirusTotal::finish(const QString &message) {
    delete std::exchange(form, nullptr);
    status->setText(message);
    controls();
}

void VirusTotal::prepare(bool uploading) {
    static const QRegularExpression apiKey(R"(\A[!-~]+\z)");
    if (!apiKey.match(key->text().trimmed()).hasMatch()) {
        finish(tr("Check your VirusTotal API key and permissions."));
        return;
    }
    const auto path = file->text();
    const auto item = detection;
    auto *job = new QFutureWatcher<Sample>(this);
    preparing = job;
    status->setText(tr("Checking the file and calculating SHA-256…"));
    controls();
    connect(job, &QFutureWatcherBase::finished, this, [this, path, item, job, uploading] {
        const auto release = qScopeGuard([watcher = QPointer(job)] {
            if (watcher)
                watcher->deleteLater();
        });
        if (job != preparing)
            return;
        auto sample = job->result();
        if (!sample.error.isEmpty()) {
            preparing = nullptr;
            finish(sample.error);
            return;
        }
        const auto prompt = uploading
            ? tr("Upload this entire file to VirusTotal? It may be shared with security partners and customers.")
            : tr("Send only this SHA-256 to VirusTotal to look up a report?");
        QMessageBox confirm(QMessageBox::Question, "VirusTotal", prompt, QMessageBox::Yes | QMessageBox::No, this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::No);
        QString description = path;
        if (!item.threat.isEmpty() && item.path != path)
            description = tr("Quarantine") + " · " + item.path + "\n" + path;
        confirm.setInformativeText(description + "\n" + QLocale().formattedDataSize(sample.size)
                                   + "\nSHA-256  " + sample.digest);
        // The modal event loop can cancel this preparation or start a new one.
        const auto answer = confirm.exec();
        if (job != preparing)
            return;
        preparing = nullptr;
        if (answer != QMessageBox::Yes) {
            finish(tr("Check cancelled."));
            return;
        }
        analysis.clear();
        report = {};
        digest = sample.digest;
        details->setPlainText("SHA-256  " + digest);
        if (!uploading) {
            request(Step::Lookup, QUrl(api + "files/" + digest));
            return;
        }
        form = new QHttpMultiPart(QHttpMultiPart::FormDataType, this);
        if (!attachSample(form, sample)) {
            finish(tr("Could not prepare the file for upload."));
            return;
        }
        if (sample.size > 32 * MiB)
            request(Step::UploadUrl, QUrl(api + "files/upload_url"));
        else
            request(Step::Upload, QUrl(api + "files"));
    });
    job->setFuture(QtConcurrent::run([path, item, uploading](QPromise<Sample> &promise) {
        Sample sample;
        sample.error = readSample(sample, path, item, uploading, promise);
        promise.addResult(std::move(sample));
    }));
}

void VirusTotal::request(Step step, const QUrl &url) {
    QNetworkRequest req(url);
    req.setRawHeader("x-apikey", key->text().trimmed().toLatin1());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(60000);
    status->setText(tr("Contacting VirusTotal…"));
    if (step == Step::Upload) {
        reply = network->post(req, form);
        form->setParent(reply);
        form = nullptr;
        connect(reply, &QNetworkReply::uploadProgress, this, [this](qint64 sent, qint64 total) {
            if (total > 0)
                status->setText(tr("Uploading to VirusTotal… %1%").arg(sent * 100 / total));
        });
    } else {
        reply = network->get(req);
    }
    controls();
    connect(reply, &QNetworkReply::finished, this, [this, step] {
        auto *done = std::exchange(reply, nullptr);
        done->deleteLater();
        const int code = done->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code < 200 || code >= 300 || done->error() != QNetworkReply::NoError) {
            finish(requestError(code, step == Step::Lookup));
            return;
        }
        received(step, QJsonDocument::fromJson(done->readAll()).object());
    });
}

void VirusTotal::poll() {
    ++polls;
    request(Step::Analysis, QUrl(api + "analyses/" + QUrl::toPercentEncoding(analysis)));
}

void VirusTotal::received(Step step, const QJsonObject &response) {
    const auto data = response["data"];
    const auto object = data.toObject();
    const auto id = object["id"].toString();
    const auto attributes = object["attributes"].toObject();
    const auto invalid = tr("VirusTotal returned an invalid response.");
    if (step == Step::UploadUrl) {
        QUrl url(data.toString(), QUrl::StrictMode);
        if (url.scheme() == "http")
            url.setScheme("https");
        if (!trustedUpload(url)) {
            finish(tr("VirusTotal returned an untrusted upload address."));
            return;
        }
        request(Step::Upload, url);
        return;
    }
    if (step == Step::Lookup) {
        if (object["type"] != "file" || id != digest)
            finish(invalid);
        else
            showReport(attributes, true);
        return;
    }
    if (object["type"] != "analysis" || id.isEmpty() || id.size() > 512 || id == "." || id == "..") {
        finish(invalid);
        return;
    }
    if (step == Step::Upload) {
        analysis = id;
        polls = 0;
    } else {
        const auto hash = response["meta"]["file_info"]["sha256"].toString();
        const auto state = attributes["status"].toString();
        if (id != analysis || (!hash.isEmpty() && hash != digest)) {
            finish(invalid);
            return;
        }
        if (state == "completed") {
            showReport(attributes, false);
            return;
        }
        if (state != "queued" && state != "in-progress") {
            finish(invalid);
            return;
        }
    }
    if (polls >= 15) {
        finish(tr("Analysis is still pending. Check again later."));
        return;
    }
    status->setText(tr("VirusTotal is analyzing the file. Checking again in 20 seconds…"));
    timer.start();
    controls();
}

void VirusTotal::showReport(const QJsonObject &attributes, bool lookup) {
    const auto stats = attributes[lookup ? "last_analysis_stats" : "stats"].toObject();
    const int malicious = stats["malicious"].toInt(-1);
    const int suspicious = stats["suspicious"].toInt(-1);
    const int undetected = stats["undetected"].toInt(-1);
    const int harmless = stats["harmless"].toInt(0);
    if (malicious < 0 || suspicious < 0 || undetected < 0 || harmless < 0) {
        finish(tr("VirusTotal returned an invalid response."));
        return;
    }
    analysis.clear();
    report = {{"source", "VirusTotal"}, {"sha256", digest}, {"malicious", malicious},
              {"suspicious", suspicious}, {"undetected", undetected}, {"harmless", harmless}};
    if (!detection.threat.isEmpty())
        report.insert("clamav", detectionLabel(detection.threat));
    QStringList lines{"SHA-256  " + digest};
    const auto timestamp = attributes[lookup ? "last_analysis_date" : "date"].toInteger();
    if (timestamp > 0) {
        const auto date = QDateTime::fromSecsSinceEpoch(timestamp);
        lines << tr("Analyzed on %1").arg(displayTimestamp(date));
        report.insert("date", date.toUTC().toString(Qt::ISODate));
    }
    const qint64 timeouts = stats["timeout"].toInteger() + stats["confirmed-timeout"].toInteger();
    const auto failures = stats["failure"].toInt();
    const auto unsupported = stats["type-unsupported"].toInt();
    if (timeouts || failures || unsupported) {
        lines << tr("Timeouts %1   ·   Failures %2   ·   Unsupported %3").arg(timeouts).arg(failures).arg(unsupported);
        report.insert("timeouts", timeouts);
        report.insert("failures", failures);
        report.insert("unsupported", unsupported);
    }
    const auto results = attributes[lookup ? "last_analysis_results" : "results"].toObject();
    QJsonObject hits;
    for (auto it = results.begin(); it != results.end(); ++it) {
        const auto result = it.value().toObject();
        const auto category = result["category"].toString();
        if (category == "malicious" || category == "suspicious") {
            const auto engine = detectionLabel(it.key());
            const auto signature = detectionLabel(result["result"].toString());
            const auto verdict = category == "malicious" ? tr("Malicious") : tr("Suspicious");
            lines << engine + "   ·   " + verdict + "   ·   " + signature;
            if (hits.size() < 30)
                hits.insert(engine, category + " " + signature);
        }
    }
    if (!hits.isEmpty())
        report.insert("detections", hits);
    details->setPlainText(lines.join('\n'));
    finish(tr("Malicious %1   ·   Suspicious %2   ·   Undetected %3   ·   Harmless %4")
               .arg(malicious).arg(suspicious).arg(undetected).arg(harmless));
}
}
