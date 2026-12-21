#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include <memory>
#include <optional>

namespace luna {

struct Reading {
    QByteArray fingerprint;
    int rssi;
};

// The phone signs a fresh notification and the RSSI it measured on that link.
// The pinned value is SHA-256 of the complete DER SubjectPublicKeyInfo.
class Challenge {
public:
    explicit Challenge(QByteArray fingerprint) : pinned(std::move(fingerprint)) {}

    QByteArray issue(qint64 now) {
        nonce.resize(16);
        if (RAND_bytes(reinterpret_cast<unsigned char *>(nonce.data()), nonce.size()) != 1)
            nonce.clear();
        issued = now;
        return nonce;
    }

    void cancel() { nonce.clear(); }

    std::optional<Reading> accept(const QByteArray &packet, qint64 now) {
        constexpr int keySize = 91; // uncompressed P-256, named curve
        constexpr int header = keySize + 1;
        if (nonce.isEmpty() || now < issued || now - issued > 1800
                || packet.size() <= header || packet.size() > header + 72)
            return {};
        const auto rssi = static_cast<qint8>(packet.at(0));
        if (rssi >= 0 || rssi < -126) return {};
        const auto der = packet.mid(1, keySize);
        const auto fingerprint = QCryptographicHash::hash(der, QCryptographicHash::Sha256).toHex();
        if (!pinned.isEmpty() && pinned != fingerprint) return {};

        const auto *start = reinterpret_cast<const unsigned char *>(der.constData());
        const auto *cursor = start;
        std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(
            d2i_PUBKEY(nullptr, &cursor, keySize), EVP_PKEY_free);
        char group[64]{};
        if (!key || cursor != start + keySize || !EVP_PKEY_is_a(key.get(), "EC")
                || EVP_PKEY_get_group_name(key.get(), group, sizeof group, nullptr) != 1
                || QByteArrayView(group) != "prime256v1")
            return {};
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        const auto message = QByteArrayLiteral("Luna proximity v1") + nonce + packet.first(1);
        if (!ctx || EVP_DigestVerifyInit(ctx.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1
                || EVP_DigestVerify(ctx.get(),
                    reinterpret_cast<const unsigned char *>(packet.constData() + header), packet.size() - header,
                    reinterpret_cast<const unsigned char *>(message.constData()), message.size()) != 1)
            return {};
        cancel();
        return Reading{fingerprint, rssi};
    }

private:
    const QByteArray pinned;
    QByteArray nonce;
    qint64 issued = 0;
};

} // namespace luna
