package io.github.alextjy.luna.nearby;

import java.security.KeyPairGenerator;
import java.security.spec.ECGenParameterSpec;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.util.HexFormat;

// Feed challenges from the isolated BlueZ test through the same Java encoder as Android.
public final class Phone {
    public static void main(String[] args) throws Exception {
        var generator = KeyPairGenerator.getInstance("EC");
        generator.initialize(new ECGenParameterSpec("secp256r1"));
        var key = generator.generateKeyPair();
        System.out.println(Proof.fingerprint(key));
        var input = new BufferedReader(new InputStreamReader(System.in));
        for (String line; (line = input.readLine()) != null; ) {
            byte[] nonce = HexFormat.of().parseHex(line);
            System.out.println(HexFormat.of().formatHex(Proof.sign(key, nonce, -55)));
        }
    }
}
