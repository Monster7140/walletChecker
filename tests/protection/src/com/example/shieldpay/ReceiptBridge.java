package com.example.shieldpay;

import android.webkit.JavascriptInterface;

public class ReceiptBridge {
    @JavascriptInterface
    public String version() {
        return "receipt-1";
    }
}
