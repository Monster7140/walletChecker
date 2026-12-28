package com.example.shieldpay;

import javax.crypto.Cipher;
import javax.crypto.spec.SecretKeySpec;

public class CardVault {
    public static byte[] seal(String text) throws Exception {
        SecretKeySpec key = new SecretKeySpec("ShieldPayKey1234".getBytes("UTF-8"), "AES");
        Cipher cipher = Cipher.getInstance("AES/ECB/PKCS5Padding");
        cipher.init(Cipher.ENCRYPT_MODE, key);
        return cipher.doFinal(text.getBytes("UTF-8"));
    }
}
