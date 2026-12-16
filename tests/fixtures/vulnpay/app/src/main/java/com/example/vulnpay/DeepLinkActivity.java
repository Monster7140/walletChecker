package com.example.vulnpay;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.webkit.WebView;

// Data-flow fixture: every sink below is reached only through variables or other methods,
// so line-only rules cannot see them.
public class DeepLinkActivity extends Activity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Uri data = getIntent().getData();
        String target = data.getQueryParameter("url");
        String page = "https://pay.example.org/" + target;
        WebView web = new WebView(this);
        web.loadUrl(page);                                   // WEB-LOADURL-INTENT (intra-file)

        Intent next = (Intent) getIntent().getParcelableExtra("next");
        Intent forward = next;
        startActivity(forward);                              // IPC-INTENT-REDIRECT

        String orderId = data.getQueryParameter("order");
        new ReceiptStore(this).find(orderId);                // cross-file -> STORE-SQL-INJECTION
    }

    void notifyPinChanged(String newPin) {
        Intent b = new Intent("com.example.vulnpay.PIN_CHANGED");
        b.putExtra("pin", newPin);
        sendBroadcast(b);                                    // IPC-SENSITIVE-BROADCAST
    }
}
