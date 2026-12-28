#!/usr/bin/env python3
"""APK import tests: protection detection, honest reporting and mapping.txt support.

Usage: python tests/protection/run_protection_tests.py path/to/WalletChecker[.exe]
Needs the bundled jadx and Java (tools/fetch_tools.ps1). The four APKs in apk/ are the same small app,
unprotected, processed by R8, with encrypted strings, and with its code removed as a packer does.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

APKS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "apk")
failures = []


def check(ok, text):
    if not ok:
        failures.append(text)


def scan(exe, apk, *extra):
    out = os.path.join(tempfile.mkdtemp(), "r.json")
    html = out[:-4] + "html"
    p = subprocess.run([exe, "--scan", apk, "--json", out, "--html", html] + list(extra), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if not os.path.exists(out):
        sys.exit("scan of %s failed:\n%s" % (apk, p.stderr.decode("utf-8", "replace")))
    with open(out, encoding="utf-8") as f:
        data = json.load(f)
    with open(html, encoding="utf-8") as f:
        data["html"] = f.read()
    data["exit"] = p.returncode
    data["rules"] = {f["ruleId"] for f in data["findings"]}
    data["level"] = data["meta"]["protection"]["level"]
    return data


def main():
    exe = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else "WalletChecker"
    code_rules = {"CRYPTO-HARDCODED-KEY", "CRYPTO-ECB-MODE", "NET-CLEARTEXT-URL", "LOG-SENSITIVE", "WEB-JS-INTERFACE",
                  "WEB-LOADURL-INTENT", "STORE-SENSITIVE-PREFS", "STORE-WORLD-READABLE"}
    backdoor = {"AUTH-HARDCODED-CREDENTIAL", "AUTH-HARDCODED-CREDENTIAL-FIELD"}

    plain = scan(exe, os.path.join(APKS, "plain.apk"))
    check(plain["level"] == "none", "plain: level is %s" % plain["level"])
    check(not plain["meta"]["warnings"], "plain: unexpected warnings %s" % plain["meta"]["warnings"])
    check(code_rules <= plain["rules"], "plain: missing %s" % sorted(code_rules - plain["rules"]))
    check(backdoor & plain["rules"], "plain: backdoor not found")
    check("RES-NO-ROOT-DETECTION" not in plain["rules"], "plain: root check not recognised")

    r8 = scan(exe, os.path.join(APKS, "r8.apk"))
    check(r8["level"] == "obfuscated", "r8: level is %s" % r8["level"])
    check(code_rules <= r8["rules"], "r8: missing %s" % sorted(code_rules - r8["rules"]))
    check(backdoor & r8["rules"], "r8: backdoor not found")
    check(any("mapping.txt" in w for w in r8["meta"]["warnings"]), "r8: no mapping.txt advice")
    check(not any(f["likelyLibrary"] for f in r8["findings"]), "r8: app code marked as library")

    enc = scan(exe, os.path.join(APKS, "enc.apk"))
    check(enc["level"] == "strings-encrypted", "enc: level is %s" % enc["level"])
    check(any("INCOMPLETE" in w for w in enc["meta"]["warnings"]), "enc: no incomplete warning")
    check("RES-NO-ROOT-DETECTION" not in enc["rules"], "enc: claims there is no root detection")

    packed = scan(exe, os.path.join(APKS, "packed.apk"), "--fail-on", "critical")
    check(packed["level"] == "packed", "packed: level is %s" % packed["level"])
    check(packed["meta"]["score"] is None and packed["meta"]["grade"] == "?", "packed: still graded")
    check("INCOMPLETE" in packed["html"], "packed: HTML report does not say the results are incomplete")
    check("RES-NO-ROOT-DETECTION" not in packed["rules"], "packed: claims there is no root detection")
    check(packed["exit"] == 3, "packed: --fail-on exit code is %d, expected 3" % packed["exit"])

    d = tempfile.mkdtemp()
    shutil.copy(os.path.join(APKS, "r8.apk"), os.path.join(d, "r8.apk"))
    shutil.copy(os.path.join(APKS, "r8.mapping"), os.path.join(d, "mapping.txt"))
    mapped = scan(exe, os.path.join(d, "r8.apk"))
    check(mapped["meta"]["protection"]["namesRestored"], "mapping: mapping.txt next to the APK was not used")
    check(any(f["relPath"].endswith("shieldpay/CardVault.java") for f in mapped["findings"]), "mapping: names not restored")

    if failures:
        print("FAILED:\n  " + "\n  ".join(failures))
        return 1
    print("All protection tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
