package io.github.alextjy.luna.nearby;

import java.nio.charset.StandardCharsets;
import java.nio.ByteBuffer;
import java.security.GeneralSecurityException;
import java.security.KeyPair;
import java.security.MessageDigest;
import java.security.Signature;
import java.util.Locale;
import java.util.UUID;

final class Proof {
    static final UUID SERVICE = UUID.fromString("f5bdbba7-19ea-4ebc-b096-5dcc26b6dd60");
    static final UUID CHARACTERISTIC = UUID.fromString("210e714d-bced-430f-8a25-47714502c8b2");
    static final UUID CCC = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    static final int MIN_MTU = 167; // ATT header + RSSI + 91-byte SPKI + at most 72 bytes of DER
    private static final byte[] CONTEXT = "Luna proximity v1".getBytes(StandardCharsets.US_ASCII);

    static String fingerprint(KeyPair key) throws GeneralSecurityException {
        byte[] hash = MessageDigest.getInstance("SHA-256").digest(key.getPublic().getEncoded());
        StringBuilder code = new StringBuilder();
        for (int i = 0; i < 8; ++i) {
            if (i > 0 && i % 2 == 0) code.append(' ');
            code.append(String.format(Locale.ROOT, "%02X", hash[i]));
        }
        return code.toString();
    }

    static byte[] sign(KeyPair key, byte[] nonce, int rssi) throws GeneralSecurityException {
        byte[] publicKey = key.getPublic().getEncoded();
        if (publicKey.length != 91 || nonce.length != 16 || rssi >= 0 || rssi < -126)
            throw new GeneralSecurityException("Invalid BLE measurement");
        Signature signer = Signature.getInstance("SHA256withECDSA");
        signer.initSign(key.getPrivate());
        signer.update(CONTEXT);
        signer.update(nonce);
        signer.update((byte) rssi);
        byte[] signature = signer.sign();
        return ByteBuffer.allocate(1 + publicKey.length + signature.length)
                .put((byte) rssi).put(publicKey).put(signature).array();
    }
}
