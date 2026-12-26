#include "localsend_web.h"
#include "k1.h"
#include "language.h"
#include "skin.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFile>
#include <QFormLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QUuid>

void LocalSend::showLink(QWidget *parent, const QList<SendItem> &items) {
    if (!online())
        return;
    if (!web) {
        web = new WebShare(this, parent, items);
        web->setAttribute(Qt::WA_DeleteOnClose);
        connect(web, &QDialog::finished, this, [this] {
            web = nullptr;
            discover();
            emit statusChanged();
        });
        discover();
        emit statusChanged();
    }
    web->show();
    web->raise();
    web->activateWindow();
}

WebShare::WebShare(LocalSend *service, QWidget *parent, const QList<SendItem> &selection)
    : QDialog(parent), service(service) {
    for (const auto &item : selection)
        files.insert(item.id, item);
    setWindowTitle(sending() ? tr("Share via link") : tr("Receive via link"));
    setWindowIcon(art("networkdrive"));
    setWindowModality(Qt::WindowModal);
    auto *layout = K1::toolLayout(this);
    auto *content = new QWidget;
    auto *body = new QVBoxLayout(content);
    body->setContentsMargins(K1::pad, K1::inset, K1::pad, K1::inset);
    body->setSpacing(K1::gap);
    layout->addWidget(scrollPage(content), 1);
    auto *summary = new QLabel(sending() ? tr("Sharing %1 until you close this window.").arg(fileCount(files.size()))
                                         : tr("Anyone on this network can request an upload while this window is open."));
    summary->setWordWrap(true);
    body->addWidget(summary);
    auto *row = new QHBoxLayout;
    auto *links = new QComboBox;
    links->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    links->setFont(K1::monoFont(K1::small));
    links->setAccessibleName(tr("Local link"));
    const auto info = service->info();
    for (const auto &address : service->addresses())
        links->addItem(QString("%1://%2:%3/").arg(info["protocol"].toString(), address).arg(info["port"].toInt()));
    row->addWidget(links, 1);
    auto *copy = new QPushButton(tr("Copy link"));
    copy->setEnabled(links->count());
    connect(copy, &QPushButton::clicked, this, [links] { QApplication::clipboard()->setText(links->currentText()); });
    row->addWidget(copy);
    body->addLayout(row);
    auto *qr = new QLabel;
    qr->setAlignment(Qt::AlignCenter);
    body->addWidget(qr);
    auto display = [this, qr](const QString &url) {
        qr->clear();
        if (url.isEmpty()) {
            qr->setText(tr("No local network address available."));
            return;
        }
        qr->setProperty("url", url);
        auto *encoder = new QProcess(this);
        connect(encoder, &QProcess::finished, qr, [encoder, qr, url](int code) {
            QPixmap image;
            if (!code && qr->property("url").toString() == url && image.loadFromData(encoder->readAll(), "PNG"))
                qr->setPixmap(image);
            encoder->deleteLater();
        });
        connect(encoder, &QProcess::errorOccurred, encoder, &QObject::deleteLater);
        encoder->start("qrencode", {"-s", "5", "-o", "-", url});
    };
    connect(links, &QComboBox::currentTextChanged, this, display);
    display(links->currentText());
    if (info["protocol"] == "https") {
        auto *note = new QLabel(tr("The browser may ask you to confirm this computer’s self-signed certificate."));
        note->setWordWrap(true);
        layout->addWidget(note);
    }
    automatic = new QCheckBox(sending() ? tr("Allow downloads without approval") : tr("Accept browser uploads automatically"));
    automatic->setChecked(service->settings()[sending() ? "autoDownload" : "autoUpload"].toBool());
    body->addWidget(automatic);
    passcode = new QLineEdit;
    passcode->setMaxLength(12);
    passcode->setPlaceholderText(tr("No PIN"));
    passcode->setEchoMode(QLineEdit::Password);
    if (!sending()) {
        passcode->setText(service->settings()["pin"].toString());
        passcode->setReadOnly(true);
    }
    auto *form = new QFormLayout;
    form->addRow(sending() ? tr("Download PIN (optional)") : tr("Receive PIN"), passcode);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    body->addLayout(form);
    activity = new QLabel;
    activity->setWordWrap(true);
    auto *actions = K1::footer(layout);
    actions->addWidget(activity, 1);
    auto *close = new QPushButton(tr("Stop sharing"));
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    actions->addWidget(close);
    connect(passcode, &QLineEdit::textChanged, this, [this] {
        sessions.clear();
        attempts.clear();
        if (pending)
            pending->reject();
    });
    resizeForScreen(this, {420, 430});
}

bool WebShare::autoAccept() const {
    return automatic->isChecked();
}

void WebShare::prepare(QObject *request, const QHostAddress &address, const QString &pin,
                       std::function<void(int, QJsonObject)> respond) {
    if (!sending())
        return respond(404, {});
    if (attempts.value(address) >= 3)
        return respond(429, {});
    if (!passcode->text().isEmpty() && passcode->text() != pin) {
        if (!pin.isEmpty() && attempts.size() < 256)
            ++attempts[address];
        return respond(401, {});
    }
    attempts.remove(address);
    if (pending || sessions.size() >= 128)
        return respond(409, {});
    if (autoAccept())
        return grant(address, respond);
    auto *confirm = new QMessageBox(QMessageBox::Question, "LocalSend",
        tr("Allow %1 to download %2?").arg(address.toString(), fileCount(files.size())),
        QMessageBox::Yes | QMessageBox::No, this);
    pending = confirm;
    confirm->setDefaultButton(QMessageBox::No);
    confirm->setAttribute(Qt::WA_DeleteOnClose);
    connect(request, &QObject::destroyed, confirm, &QDialog::reject, Qt::QueuedConnection);
    connect(confirm, &QDialog::finished, request, [this, address, respond](int choice) {
        if (choice == QMessageBox::Yes)
            grant(address, respond);
        else
            respond(403, {});
    });
    confirm->open();
}

void WebShare::grant(const QHostAddress &address, std::function<void(int, QJsonObject)> respond) {
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    sessions.insert(id, address);
    QJsonObject entries;
    for (const auto &item : std::as_const(files))
        entries[item.id] = item.metadata(files.size() == 1);
    activity->setText(tr("Sharing with %1").arg(address.toString()));
    respond(200, {{"sessionId", id}, {"info", service->info()}, {"files", entries}});
}

SendItem WebShare::download(const QHostAddress &address, const QString &session, const QString &fileId) const {
    if (sessions.value(session) != address)
        return {};
    return files.value(fileId);
}

QByteArray WebShare::page() const {
    QFile file(":/src/localsend.html");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonObject labels{{"download", sending()}, {"send", tr("Send")}, {"get", tr("Download")},
                       {"receive", tr("Receive via link")}, {"share", tr("Share via link")},
                       {"pin", tr("PIN")}, {"choose", tr("Files to send")}, {"cancel", tr("Cancel")},
                       {"wait", tr("Waiting for the other device…")}, {"done", tr("Finished")},
                       {"error", tr("Transfer failed.")}, {"message", tr("Text")}, {"retry", tr("Check your PIN.")}};
    // The web client can be opened offline, with only this response available.
    static const QByteArray theme = [] {
        using namespace K1;
        QByteArray css;
        const auto variable = [&css](const QByteArray &key, const QByteArray &value) {
            css += "--" + key + ":" + value + ";";
        };
        variable("mist", mist);
        variable("text", text);
        variable("paper", paper);
        variable("blue", blue);
        variable("accent", accent);
        variable("ink", ink);
        variable("line", line);
        variable("rule", rule);
        variable("field", field);
        variable("start", railStart);
        variable("tools", tools);
        variable("success", success);
        variable("danger", danger);
        variable("muted", muted);
        variable("link", K1::link);
        variable("hover", hover);
        variable("body", QByteArray::number(K1::body) + "px");
        variable("heading", QByteArray::number(heading) + "px");
        variable("stripe", QByteArray::number(stripe) + "px");
        variable("radius", QByteArray::number(radius) + "px");
        variable("tight", QByteArray::number(tight) + "px");
        variable("gap", QByteArray::number(gap) + "px");
        variable("inset", QByteArray::number(inset) + "px");
        variable("group", QByteArray::number(group) + "px");
        variable("touch", QByteArray::number(touch) + "px");
        variable("pad", QByteArray::number(pad) + "px");
        variable("button", QByteArray::number(buttonHeight) + "px");
        variable("sans", sans);
        variable("mono", mono);
        for (const QByteArray name : {"normal", "default", "down", "hot", "icon"}) {
            const auto resource = name == "icon" ? QByteArray(":/art/networkdrive") : ":/k1/controls/button-" + name;
            QFile image(resource + ".png");
            if (image.open(QIODevice::ReadOnly))
                variable(name, "url(data:image/png;base64," + image.readAll().toBase64() + ")");
        }
        return css;
    }();
    return file.readAll().replace("@lang@", QLocale().name().replace('_', '-').toUtf8())
        .replace("/*K1*/", theme)
        .replace("/*LUNA*/", QJsonDocument(labels).toJson(QJsonDocument::Compact).replace("<", "\\u003c"));
}
