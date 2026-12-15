#!/usr/bin/env python3
# Mock llama-server for tests: OpenAI-compatible streaming endpoint with a canned answer.
import json, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer
port = int(sys.argv[sys.argv.index('--port') + 1])
print("mock llama-server args:", " ".join(sys.argv[1:]), flush=True)
ANSWER = """VERDICT: TRUE_POSITIVE
RISK: The AES key is a constant in the APK, so anyone can decompile it and decrypt stored card data.
FIX:
```java
FIXED_CODE
```
NOTES: Migrate existing ciphertext on first launch."""
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        self.send_response(200); self.end_headers(); self.wfile.write(b'{"status":"ok"}')
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        user = body['messages'][1]['content']
        # echo back the context with the flagged line modified to prove diff/apply logic
        code = user.split('Code (the flagged line')[1].split('```')[1].split('\n',1)[1]
        lines = []
        for l in code.splitlines():
            t = l.split(' | ',1)[1] if ' | ' in l else l
            if l.startswith('>>'):
                t = t.replace('new SecretKeySpec("MySecretKey12345".getBytes(), "AES")', 'KeystoreHelper.getOrCreateKey("card_key")').replace('SecretKeySpec key', 'SecretKey key')
                t = t + '  // fixed' if 'fixed' not in t and 'Keystore' not in t else t
            lines.append(t)
        ans = ANSWER.replace('FIXED_CODE', '\n'.join(lines))
        self.send_response(200); self.send_header('Content-Type','text/event-stream'); self.end_headers()
        for i in range(0, len(ans), 12):
            chunk = {"choices":[{"delta":{"content":ans[i:i+12]}}]}
            self.wfile.write(("data: " + json.dumps(chunk) + "\n\n").encode()); self.wfile.flush(); time.sleep(0.002)
        self.wfile.write(b"data: [DONE]\n\n")
HTTPServer(('127.0.0.1', port), H).serve_forever()
