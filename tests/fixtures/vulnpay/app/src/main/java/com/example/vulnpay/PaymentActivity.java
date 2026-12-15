package com.example.vulnpay;

import android.app.Activity;
import android.content.SharedPreferences;
import android.database.sqlite.SQLiteDatabase;
import android.net.http.SslError;
import android.os.Bundle;
import android.util.Log;
import android.webkit.SslErrorHandler;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import java.math.BigDecimal;
import javax.net.ssl.HostnameVerifier;
import javax.net.ssl.SSLSession;
import javax.net.ssl.X509TrustManager;
import java.security.cert.X509Certificate;

public class PaymentActivity extends Activity {
    private static final String BASE_URL = "http://api.vulnpay.com/v1/";
    private double totalAmount;
    private String cardNumber;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        WebView web = new WebView(this);
        web.getSettings().setJavaScriptEnabled(true);
        web.addJavascriptInterface(new Object(), "Pay");
        web.getSettings().setAllowUniversalAccessFromFileURLs(true);
        WebView.setWebContentsDebuggingEnabled(true);
        web.loadUrl(getIntent().getStringExtra("url"));
        web.setWebViewClient(new WebViewClient() {
            @Override
            public void onReceivedSslError(WebView view, SslErrorHandler handler, SslError error) {
                handler.proceed();
            }
        });
        String password = "x";
        Log.d("Auth", "Login with password: " + password);
        SharedPreferences prefs = getSharedPreferences("p", MODE_PRIVATE);
        prefs.edit().putString("auth_token", "abc").apply();
        SQLiteDatabase db = openOrCreateDatabase("tx", MODE_PRIVATE, null);
        db.rawQuery("SELECT * FROM tx WHERE user = '" + cardNumber + "'", null);
        BigDecimal fee = new BigDecimal(0.1);
        BigDecimal share = fee.divide(BigDecimal.valueOf(3));
        String status = getIntent().getStringExtra("status");
        if (status == "SUCCESS") {
            Log.i("Pay", "done");
        }
        try {
            Thread.sleep(10);
        } catch (InterruptedException e) {
        }
    }

    static class TrustAll implements X509TrustManager {
        public void checkClientTrusted(X509Certificate[] chain, String authType) {}
        public void checkServerTrusted(X509Certificate[] chain, String authType) {
        }
        public X509Certificate[] getAcceptedIssuers() { return new X509Certificate[0]; }
    }

    static class AllowAll implements HostnameVerifier {
        public boolean verify(String hostname, SSLSession session) {
            return true;
        }
    }
}
