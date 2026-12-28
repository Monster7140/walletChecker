package com.example.shieldpay;

import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

public class ApiClient implements Runnable {
    private final LoginForm form;

    public ApiClient(LoginForm form) {
        this.form = form;
    }

    @Override
    public void run() {
        try {
            HttpURLConnection c = (HttpURLConnection) new URL("http://api.shieldpay.com/login").openConnection();
            c.setDoOutput(true);
            c.setRequestMethod("POST");
            OutputStream out = c.getOutputStream();
            out.write(CardVault.seal(form.body()));
            out.close();
            c.getResponseCode();
        } catch (Exception e) {
            throw new IllegalStateException("login request failed", e);
        }
    }
}
