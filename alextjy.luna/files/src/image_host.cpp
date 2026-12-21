#include "image_host.h"
#include "components.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QUrlQuery>

namespace {
constexpr int responseLimit = 1024 * 1024;
}

ImageHost::ImageHost(QObject *parent, const HostSettings &settings) : QObject(parent), settings(settings) {
    network.setProxy(QNetworkProxy::NoProxy);
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] { fail(tr("Upload timed out. Check the destination.")); });
    engine.setStandardErrorFile(QProcess::nullDevice());
    connect(&engine, &QProcess::errorOccurred, this, [this] {
        if (timeout.isActive())
            fail(tr("Could not run the upload engine."));
    });
    connect(&engine, &QProcess::finished, this, [this] {
        if (timeout.isActive())
            fail(tr("The upload engine stopped."));
    });
    connect(&engine, &QProcess::readyReadStandardOutput, this, [this] {
        if (!timeout.isActive())
            return;
        if (engine.bytesAvailable() > responseLimit)
            return fail(tr("Invalid upload response."));
        if (engine.canReadLine())
            parse(engine.readLine());
    });
}

ImageHost::~ImageHost() {
    cancel();
    if (engine.state() != QProcess::NotRunning)
        engine.waitForFinished(1000);
}

void ImageHost::cancel() {
    timeout.stop();
    if (reply) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
        reply = nullptr;
    }
    if (engine.state() != QProcess::NotRunning)
        engine.kill();
}

void ImageHost::fail(const QString &error) {
    cancel();
    emit completed({}, error, true);
}

void ImageHost::upload(const QString &path) {
    const QFileInfo file(path);
    if (!file.isFile() || !file.isReadable()) {
        emit completed({}, tr("Cannot open %1.").arg(path), false);
        return;
    }
    timeout.start(10 * 60 * 1000);
    if (settings.standalone)
        submit(file.absoluteFilePath());
    else
        request(file.absoluteFilePath());
}

void ImageHost::submit(const QString &path) {
    if (engine.state() == QProcess::NotRunning) {
        QFile script(":/src/upload.mjs");
        const auto cli = componentExecutable(Component::ImageHost);
        if (cli.isEmpty() || !script.open(QIODevice::ReadOnly))
            return fail(tr("Could not run the upload engine."));
        engine.start("node", {"--input-type=module", "--eval", QString::fromUtf8(script.readAll()), cli});
    }
    QJsonObject input{{"path", path}};
    if (!settings.provider.isEmpty())
        input["picBed"] = settings.provider;
    if (!settings.profile.isEmpty())
        input["configName"] = settings.profile;
    const auto line = QJsonDocument(input).toJson(QJsonDocument::Compact) + '\n';
    if (engine.write(line) != line.size())
        fail(tr("Could not run the upload engine."));
}

void ImageHost::request(const QString &path) {
    // The path protocol is local only. Never forward paths or access keys on a redirect.
    QUrl url("http://127.0.0.1/upload");
    url.setPort(settings.port);
    QUrlQuery query;
    const auto add = [&](const QString &name, const QString &value) {
        if (!value.isEmpty())
            query.addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    };
    add("key", settings.key);
    add("picbed", settings.provider);
    add("configName", settings.profile);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject input{{"list", QJsonArray{path}}};
    reply = network.post(request, QJsonDocument(input).toJson(QJsonDocument::Compact));
    reply->setReadBufferSize(responseLimit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [this] {
        if (reply->bytesAvailable() > responseLimit)
            fail(tr("Invalid upload response."));
    });
    connect(reply, &QNetworkReply::finished, this, [this] {
        auto *result = reply;
        reply = nullptr;
        result->deleteLater();
        const auto status = result->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403)
            return fail(tr("Check the upload access key."));
        if (!status || (status < 300 && result->error() != QNetworkReply::NoError))
            return fail(tr("Cannot reach the local upload service. Check the port or choose the on-demand engine."));
        if (status < 200 || status >= 300) {
            timeout.stop();
            emit completed({}, tr("Upload failed (HTTP %1).").arg(status), false);
            return;
        }
        parse(result->readAll());
    });
}

void ImageHost::parse(const QByteArray &bytes) {
    timeout.stop();
    const auto body = QJsonDocument::fromJson(bytes).object();
    const auto results = body["result"].toArray();
    if (body["success"].isBool() && !body["success"].toBool()) {
        const auto message = body["stage"] == "finalization"
            ? tr("Already delivered. Finish saving the link in the upload service.")
            : tr("Upload failed. Check the destination and file type.");
        emit completed({}, message, false);
        return;
    }
    const auto link = results.size() == 1 ? results.first().toString().trimmed() : QString();
    const QUrl url(link, QUrl::StrictMode);
    if (!body["success"].toBool() || !url.isValid() || url.host().isEmpty() ||
        !url.userInfo().isEmpty() || (url.scheme() != "https" && url.scheme() != "http")) {
        emit completed({}, tr("The service did not return a valid web link."), false);
        return;
    }
    emit completed(link, {}, false);
}
