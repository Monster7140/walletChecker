package com.example.vulnpay;

import java.security.MessageDigest;
import java.util.Random;
import javax.crypto.Cipher;
import javax.crypto.spec.IvParameterSpec;
import javax.crypto.spec.SecretKeySpec;

public class CryptoUtil {
    private static final String API_SECRET = "sk_9f8a7b6c5d4e3f2a1b0c";
    private static final String AWS_KEY_ID = "AKIAIOSFODNN7EXAMPLE";

    public static byte[] encryptCard(String pan) throws Exception {
        SecretKeySpec key = new SecretKeySpec("MySecretKey12345".getBytes(), "AES");
        Cipher cipher = Cipher.getInstance("AES");
        cipher.init(Cipher.ENCRYPT_MODE, key);
        return cipher.doFinal(pan.getBytes());
    }

    public static byte[] encryptPin(String pin) throws Exception {
        IvParameterSpec iv = new IvParameterSpec("1234567890123456".getBytes());
        Cipher c = Cipher.getInstance("AES/CBC/PKCS5Padding");
        Cipher d = Cipher.getInstance("DESede/ECB/PKCS5Padding");
        return null;
    }

    public static String hash(String s) throws Exception {
        MessageDigest md = MessageDigest.getInstance("MD5");
        return new String(md.digest(s.getBytes()));
    }

    public static String otp() {
        // generate OTP token
        return String.valueOf(new Random().nextInt(999999));
    }

    // Log.d("x", "password " + password);  -- commented out, must not be reported
}
