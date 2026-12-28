package com.example.shieldpay;

import android.app.Activity;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.webkit.WebView;

public class TransferActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        SharedPreferences prefs = getSharedPreferences("transfer", MODE_WORLD_READABLE);
        prefs.edit().putString("auth_token", getIntent().getStringExtra("auth_token")).apply();
        WebView web = new WebView(this);
        web.getSettings().setJavaScriptEnabled(true);
        web.addJavascriptInterface(new ReceiptBridge(), "receipt");
        web.loadUrl(getIntent().getStringExtra("url"));
        setContentView(web);
    }
}
