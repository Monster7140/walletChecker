package com.example.safepay

import android.os.Bundle
import android.view.WindowManager
import androidx.appcompat.app.AppCompatActivity
import java.math.BigDecimal
import java.math.RoundingMode
import java.security.SecureRandom
import javax.crypto.Cipher
import com.google.android.play.core.integrity.IntegrityManagerFactory

class CheckoutActivity : AppCompatActivity() {
    private val amount: BigDecimal = BigDecimal("19.99")
    private val passwordKey = "user_password"

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.setFlags(WindowManager.LayoutParams.FLAG_SECURE, WindowManager.LayoutParams.FLAG_SECURE)
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        val share = amount.divide(BigDecimal(3), 2, RoundingMode.HALF_EVEN)
        val nonce = ByteArray(16).also { SecureRandom().nextBytes(it) }
        val integrity = IntegrityManagerFactory.createStandard(this)
        if (BuildConfig.DEBUG) android.util.Log.d("Checkout", "share computed")
        val url = "https://api.safepay.com/v1/checkout"
        val ns = "http://schemas.android.com/apk/res/android"
        if (android.os.Debug.isDebuggerConnected()) finish()
        val info = packageManager.getPackageInfo(packageName, android.content.pm.PackageManager.GET_SIGNING_CERTIFICATES)
    }
}
