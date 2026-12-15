package com.example.vulnpay

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import okhttp3.OkHttpClient
import kotlinx.coroutines.GlobalScope
import kotlinx.coroutines.launch

class Wallet(private val context: Context) {
    var balance: Double = 0.0
    val client = OkHttpClient.Builder()
        .hostnameVerifier { _, _ -> true }
        .build()

    fun notifyPaid() {
        val pi = PendingIntent.getActivity(context, 0, Intent("PAID"), 0)
        GlobalScope.launch { refresh() }
        android.util.Log.i("Wallet", "OTP received $otp")
    }

    private val otp = "123456"
    private fun refresh() {}
}
