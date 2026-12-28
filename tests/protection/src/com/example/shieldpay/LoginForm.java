package com.example.shieldpay;

import java.util.LinkedHashMap;
import java.util.Map;

public class LoginForm {
    private final Map<String, String> fields = new LinkedHashMap<>();

    public void add(String name, String value) {
        fields.put(name, value);
    }

    public String body() {
        StringBuilder sb = new StringBuilder();
        for (Map.Entry<String, String> e : fields.entrySet()) {
            sb.append(e.getKey()).append('=').append(e.getValue()).append('&');
        }
        return sb.toString();
    }
}
