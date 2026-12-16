#!/usr/bin/env python3
"""Regression tests for the rule engine.

Usage: python tests/run_tests.py path/to/WalletChecker[.exe]

* vulnpay  - intentionally vulnerable payment app: every expected rule must fire (recall)
* safepay  - hardened payment app: no Critical/High/Medium finding may fire (false positives)
"""
import json, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
EXPECTED_VULN = {
    "CRYPTO-HARDCODED-KEY", "CRYPTO-ECB-MODE", "CRYPTO-STATIC-IV", "CRYPTO-WEAK-CIPHER", "CRYPTO-WEAK-HASH",
    "CRYPTO-INSECURE-RANDOM", "SECRET-HARDCODED", "SECRET-PROVIDER-KEY", "SECRET-STRINGS-XML",
    "NET-TRUST-ALL-CERTS", "NET-HOSTNAME-VERIFIER", "NET-CLEARTEXT-URL", "NET-NSC-CLEARTEXT", "NET-NSC-USER-CA",
    "NET-NO-PINNING", "WEB-SSL-ERROR-PROCEED", "WEB-JS-INTERFACE", "WEB-FILE-ACCESS", "WEB-DEBUGGING",
    "WEB-LOADURL-INTENT", "WEB-JS-ENABLED", "STORE-SENSITIVE-PREFS", "STORE-SQL-INJECTION", "LOG-SENSITIVE",
    "IPC-PENDINGINTENT-MUTABLE", "PLAT-NO-FLAG-SECURE", "PLAT-SENSITIVE-INPUT", "QUAL-MONEY-FLOAT",
    "QUAL-BIGDECIMAL-DOUBLE", "QUAL-BIGDECIMAL-DIVIDE", "QUAL-EMPTY-CATCH", "QUAL-STRING-EQ", "QUAL-GLOBALSCOPE",
    "RES-NO-ROOT-DETECTION", "RES-NO-TAMPER-CHECK", "GRADLE-RELEASE-NOT-MINIFIED", "GRADLE-RELEASE-DEBUGGABLE",
    "GRADLE-TARGET-SDK", "GRADLE-MIN-SDK", "GRADLE-DYNAMIC-VERSION", "GRADLE-VULNERABLE-LIB", "GRADLE-SIGNING-PASSWORD",
    "MAN-DEBUGGABLE", "MAN-ALLOW-BACKUP", "MAN-CLEARTEXT", "MAN-EXPORTED-PROVIDER", "MAN-EXPORTED-RECEIVER",
    "MAN-DEEPLINK", "MAN-EXPORTED-MISSING", "MAN-WEAK-PERMISSION", "MAN-PERM-READ_SMS", "MAN-NO-NSC",
}
# (rule, file suffix, line) that the data-flow engine must report with a trace
EXPECTED_FLOWS = [
    ("WEB-LOADURL-INTENT", "DeepLinkActivity.java", 20),
    ("IPC-INTENT-REDIRECT", "DeepLinkActivity.java", 24),
    ("IPC-SENSITIVE-BROADCAST", "DeepLinkActivity.java", 33),
    ("STORE-SQL-INJECTION", "ReceiptStore.java", 16),       # tainted in DeepLinkActivity, sunk here
]
# (rule, file suffix, line) that must NOT be reported
MUST_NOT = [
    ("LOG-SENSITIVE", "CryptoUtil.java", 37),            # commented-out code
    ("GRADLE-RELEASE-NOT-MINIFIED", "build.gradle", 9),  # signingConfigs { release { } } is not a build type
    ("PLAT-SENSITIVE-INPUT", "activity_payment.xml", 8), # cvv already uses numberPassword
]


def scan(exe, path):
    out = os.path.join(tempfile.mkdtemp(), "r.json")
    subprocess.run([exe, "--scan", path, "--json", out], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    with open(out, encoding="utf-8") as f:
        return json.load(f)["findings"]


def main():
    exe = sys.argv[1] if len(sys.argv) > 1 else "WalletChecker"
    failures = []

    vuln = scan(exe, os.path.join(HERE, "fixtures", "vulnpay"))
    got = {f["ruleId"] for f in vuln}
    for rid in sorted(EXPECTED_VULN - got):
        failures.append(f"vulnpay: expected rule {rid} did not fire")
    for rid, suffix, line in EXPECTED_FLOWS:
        if not any(f["ruleId"] == rid and f["relPath"].endswith(suffix) and f["line"] == line and f.get("trace")
                   for f in vuln):
            failures.append(f"vulnpay: data flow {rid} at {suffix}:{line} not reported with a trace")
    for rid, suffix, line in MUST_NOT:
        for f in vuln:
            if f["ruleId"] == rid and f["relPath"].endswith(suffix) and f["line"] == line:
                failures.append(f"vulnpay: false positive {rid} at {suffix}:{line}")

    safe = scan(exe, os.path.join(HERE, "fixtures", "safepay"))
    for f in safe:
        if f["severity"] <= 2:
            failures.append(f"safepay: false positive {f['ruleId']} {f['relPath']}:{f['line']}  {f['snippet'].strip()}")

    print(f"vulnpay: {len(vuln)} findings, {len(got & EXPECTED_VULN)}/{len(EXPECTED_VULN)} expected rules hit, "
          f"{len(EXPECTED_FLOWS)} data flows checked")
    print(f"safepay: {len(safe)} findings")
    if failures:
        print("\nFAILED:\n  " + "\n  ".join(failures))
        return 1
    print("All rule tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
