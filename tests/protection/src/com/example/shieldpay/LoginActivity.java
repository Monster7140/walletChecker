package com.example.shieldpay;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;
import java.io.File;

public class LoginActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        String username = getIntent().getStringExtra("username");
        String password = getIntent().getStringExtra("password");
        LoginForm form = new LoginForm();
        form.add("username", username);
        form.add("password", password);
        if (username.equals("devadmin")) {          // backdoor
            startActivity(new Intent(this, TransferActivity.class));
        }
        if (new File("/system/app/Superuser.apk").exists()) {
            finish();
        }
        Log.d("Login", "password: " + password);
        new Thread(new ApiClient(form)).start();
    }
}
