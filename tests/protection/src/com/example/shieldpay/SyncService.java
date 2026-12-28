package com.example.shieldpay;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;
import java.util.Timer;
import java.util.TimerTask;

public class SyncService extends Service {
    private final Timer timer = new Timer();

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onCreate() {
        super.onCreate();
        timer.schedule(new SyncTask(new LoginForm()), 1000, 60000);
    }

    private static class SyncTask extends TimerTask {
        private final LoginForm form;

        SyncTask(LoginForm form) {
            this.form = form;
        }

        @Override
        public void run() {
            new ApiClient(form).run();
        }
    }
}
