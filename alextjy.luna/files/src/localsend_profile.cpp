#include "localsend.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QSslKey>
#include <QStandardPaths>
#include <openssl/pem.h>
#include <memory>

namespace {
bool writePrivate(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    return !QFileInfo(path).isSymLink() && file.open(QIODevice::WriteOnly) &&
           file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
           file.write(data) == data.size() && file.commit();
}

QByteArray newIdentity() {
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(
        EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA", size_t(2048)), EVP_PKEY_free);
    std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
    std::unique_ptr<BIO, decltype(&BIO_free)> pem(BIO_new(BIO_s_mem()), BIO_free);
    if (!key || !cert || !pem)
        return {};
    auto *x = cert.get();
    std::unique_ptr<X509_NAME, decltype(&X509_NAME_free)> subject(X509_NAME_new(), X509_NAME_free);
    if (!subject || !X509_set_version(x, 2) || !ASN1_INTEGER_set(X509_get_serialNumber(x), 1) ||
        !X509_gmtime_adj(X509_getm_notBefore(x), -86400) || !X509_gmtime_adj(X509_getm_notAfter(x), 30L * 365 * 86400) ||
        !X509_set_pubkey(x, key.get()) ||
        !X509_NAME_add_entry_by_txt(subject.get(), "CN", MBSTRING_ASC,
                                    reinterpret_cast<const unsigned char *>("LocalSend User"), -1, -1, 0) ||
        !X509_set_subject_name(x, subject.get()) || !X509_set_issuer_name(x, subject.get()) ||
        !X509_sign(x, key.get(), EVP_sha256()) ||
        !PEM_write_bio_X509(pem.get(), x) ||
        !PEM_write_bio_PrivateKey(pem.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr))
        return {};
    char *buffer = nullptr;
    const auto length = BIO_get_mem_data(pem.get(), &buffer);
    return QByteArray(buffer, length);
}

bool validIdentity(const QByteArray &data) {
    std::unique_ptr<BIO, decltype(&BIO_free)> pem(BIO_new_mem_buf(data.constData(), data.size()), BIO_free);
    if (!pem)
        return false;
    std::unique_ptr<X509, decltype(&X509_free)> cert(
        PEM_read_bio_X509(pem.get(), nullptr, nullptr, nullptr), X509_free);
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(
        PEM_read_bio_PrivateKey(pem.get(), nullptr, nullptr, nullptr), EVP_PKEY_free);
    return cert && key && X509_check_private_key(cert.get(), key.get()) == 1 &&
           X509_verify(cert.get(), key.get()) == 1;
}
}

QString LocalSend::certificateId(const QSslCertificate &certificate) {
    if (certificate.isNull())
        return {};
    return QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex().toUpper());
}

bool LocalSend::initialize() {
    if (!fingerprint.isEmpty())
        return true;
    error = tr("Cannot open the LocalSend profile in %1.").arg(directory);
    if (QFileInfo(directory).isSymLink() || !QDir().mkpath(directory) ||
        !QFile::setPermissions(directory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return false;
    QLockFile lock(directory + "/profile.lock");
    if (!lock.tryLock(1500))
        return false;
    QFile data(directory + "/settings.json");
    if (data.exists() || QFileInfo(data).isSymLink()) {
        if (QFileInfo(data).isSymLink() || !data.open(QIODevice::ReadOnly))
            return false;
        const auto document = QJsonDocument::fromJson(data.readAll());
        if (!document.isObject())
            return false;
        state = document.object();
    }
    // A different certificate would invalidate the favorites saved on every other device.
    // Never silently replace an unreadable identity or publish a transient one.
    error = tr("Cannot load the LocalSend identity in %1.").arg(directory);
    QFile identity(directory + "/identity.pem");
    if (!identity.exists() && !QFileInfo(identity).isSymLink()) {
        const auto pem = newIdentity();
        if (pem.isEmpty() || !writePrivate(identity.fileName(), pem))
            return false;
    }
    if (QFileInfo(identity).isSymLink() || !identity.open(QIODevice::ReadOnly) ||
        !identity.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
        return false;
    const auto pem = identity.read(32768);
    if (!validIdentity(pem))
        return false;

    auto config = QSslConfiguration::defaultConfiguration();
    config.setLocalCertificate(QSslCertificate(pem));
    config.setPrivateKey(QSslKey(pem.mid(pem.indexOf("-----BEGIN PRIVATE KEY")), QSsl::Rsa));
    const auto now = QDateTime::currentDateTimeUtc();
    if (config.localCertificate().isNull() || config.privateKey().isNull() ||
        config.localCertificate().effectiveDate() > now || config.localCertificate().expiryDate() <= now)
        return false;
    config.setProtocol(QSsl::TlsV1_2OrLater);
    config.setPeerVerifyMode(QSslSocket::QueryPeer);
    server.setSslConfiguration(config);
    fingerprint = certificateId(config.localCertificate());
    error.clear();
    return true;
}

bool LocalSend::save(const QString &key, const QJsonValue &value) {
    auto next = state;
    next[key] = value;
    if (fingerprint.isEmpty() || !writePrivate(directory + "/settings.json", QJsonDocument(next).toJson(QJsonDocument::Compact))) {
        error = tr("Could not save LocalSend settings.");
        emit statusChanged();
        return false;
    }
    state = next;
    return true;
}

QString LocalSend::destination() const {
    const auto path = settings()["destination"].toString();
    if (!path.isEmpty())
        return path;
    const auto downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return downloads.isEmpty() ? QDir::homePath() : downloads;
}

bool LocalSend::isFavorite(const QString &id) const {
    return !id.isEmpty() && state["favorites"].toObject().contains(id);
}

QString LocalSend::favoriteName(const QString &id) const {
    return state["favorites"].toObject()[id].toObject()["alias"].toString();
}

bool LocalSend::setFavorite(const Peer &peer, bool keep) {
    if (peer.protocol != "https" || peer.fingerprint.isEmpty() || peer.fingerprint == fingerprint)
        return false;
    auto favorites = state["favorites"].toObject();
    if (keep)
        favorites[peer.fingerprint] = QJsonObject{{"alias", peer.name}, {"address", peer.address.toString()}, {"port", peer.port}};
    else
        favorites.remove(peer.fingerprint);
    if (!save("favorites", favorites))
        return false;
    emit peersChanged();
    return true;
}

QList<Peer> LocalSend::neighbors() const {
    QList<Peer> result;
    const auto favorites = state["favorites"].toObject();
    for (auto it = favorites.begin(); it != favorites.end(); ++it) {
        const auto details = it.value().toObject();
        auto peer = peers.value(it.key());
        if (peer.address.isNull()) {
            peer.address = QHostAddress(details["address"].toString());
            peer.port = details["port"].toInt(53317);
            peer.fingerprint = it.key();
        }
        peer.name = details["alias"].toString();
        result.append(peer);
    }
    for (const auto &peer : peers)
        if (!favorites.contains(peer.fingerprint))
            result.append(peer);
    return result;
}

void LocalSend::record(const QString &sender, const QString &path, qint64 size, const QString &message) {
    if (!settings()["history"].toBool(true))
        return;
    auto entries = history();
    entries.prepend(QJsonObject{{"sender", sender}, {"path", path}, {"size", size}, {"message", message},
                                {"time", QDateTime::currentMSecsSinceEpoch()}});
    while (entries.size() > 500)
        entries.removeLast();
    state["history"] = entries;
    // Coalesce writes and view refreshes when a folder contains many small files.
    if (!historyTimer.isActive())
        historyTimer.start(250);
}

bool LocalSend::saveHistory(const QJsonArray &entries) {
    historyTimer.stop();
    if (!save("history", entries))
        return false;
    emit historyChanged();
    return true;
}
