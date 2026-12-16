package com.example.vulnpay;

import android.content.Context;
import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;

public class ReceiptStore {
    private final SQLiteDatabase db;

    public ReceiptStore(Context context) {
        db = context.openOrCreateDatabase("receipts.db", Context.MODE_PRIVATE, null);
    }

    public Cursor find(String orderRef) {
        String sql = "SELECT * FROM receipts WHERE order_id = '" + orderRef + "'";
        return db.rawQuery(sql, null);
    }
}
