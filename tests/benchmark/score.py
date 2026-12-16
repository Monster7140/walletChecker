#!/usr/bin/env python3
"""Score WalletChecker against the benchmark corpus.

Recall: each ground-truth item in ground_truth.json counts as found when at least one
finding has one of the item's rule ids in a file whose path ends with one of the
item's file suffixes.

Precision: labels.json holds a manual TP/FP verdict for the Security findings rated
Medium or higher on the real wallet apps. A finding is keyed as "RULE-ID path:line".
Findings without a label are listed as "unlabelled" so they can be reviewed.

Usage:
  # scan every app (corpus layout: <corpus>/<app-name>/...) and score
  python3 tests/benchmark/score.py --exe build/WalletChecker --corpus ~/corpus --out results/
  # score JSON reports that already exist in a folder (<app-name>.json)
  python3 tests/benchmark/score.py --results results/ [--baseline old-results/]

Get the corpus at the pinned commits with tests/benchmark/fetch_corpus.sh.
"""
import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SEV_ORDER = ["Critical", "High", "Medium", "Low", "Info"]


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def scan(exe, app_dir, out_json):
    env = dict(os.environ, QT_QPA_PLATFORM=os.environ.get("QT_QPA_PLATFORM", "offscreen"))
    subprocess.run([exe, "--scan", app_dir, "--json", out_json], env=env,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900, check=False)


def findings_of(results_dir, app):
    path = os.path.join(results_dir, app + ".json")
    if not os.path.exists(path):
        return None
    return load(path).get("findings", [])


def item_found(item, findings):
    rules = set(item["rules"])
    for f in findings:
        if f["ruleId"] in rules and any(f["relPath"].endswith(s) for s in item["files"]):
            return True
    return False


def recall(gt, results_dir):
    rows = {}
    for app, spec in gt.items():
        findings = findings_of(results_dir, app)
        if findings is None:
            continue
        missed = [it for it in spec["items"] if not item_found(it, findings)]
        rows[app] = (len(spec["items"]) - len(missed), len(spec["items"]), missed)
    return rows


def finding_key(f):
    return "%s %s:%d" % (f["ruleId"], f["relPath"], f["line"])


def precision(labels, results_dir):
    rows = {}
    for app, verdicts in labels.items():
        if app.startswith("_"):
            continue
        findings = findings_of(results_dir, app)
        if findings is None:
            continue
        tp = fp = 0
        unlabelled, fps = [], []
        for f in findings:
            if f["category"] != "Security" or f["severityLabel"] not in ("Critical", "High", "Medium"):
                continue
            v = verdicts.get(finding_key(f))
            if v is None:
                unlabelled.append(finding_key(f))
            elif v["verdict"] == "TP":
                tp += 1
            else:
                fp += 1
                fps.append((finding_key(f), v.get("why", "")))
        rows[app] = (tp, fp, unlabelled, fps)
    return rows


def counts(results_dir, apps):
    out = {}
    for app in apps:
        findings = findings_of(results_dir, app)
        if findings is None:
            continue
        c = {s: 0 for s in SEV_ORDER}
        for f in findings:
            c[f["severityLabel"]] = c.get(f["severityLabel"], 0) + 1
        out[app] = (len(findings), c)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", help="WalletChecker executable (scans the corpus first)")
    ap.add_argument("--corpus", help="folder that holds one sub-folder per app")
    ap.add_argument("--out", help="where scan results go (with --exe)")
    ap.add_argument("--results", help="folder with existing <app>.json reports")
    ap.add_argument("--baseline", help="older results folder to compare against")
    ap.add_argument("--min-recall", type=float, default=0.0,
                    help="exit 1 if overall recall is below this fraction")
    a = ap.parse_args()

    gt = load(os.path.join(HERE, "ground_truth.json"))
    labels = load(os.path.join(HERE, "labels.json"))

    results = a.results
    if a.exe:
        if not (a.corpus and a.out):
            ap.error("--exe needs --corpus and --out")
        os.makedirs(a.out, exist_ok=True)
        for app in sorted(os.listdir(a.corpus)):
            d = os.path.join(a.corpus, app)
            if os.path.isdir(d):
                print("scanning", app, file=sys.stderr)
                scan(a.exe, d, os.path.join(a.out, app + ".json"))
        results = a.out
    if not results:
        ap.error("give --results or --exe/--corpus/--out")

    print("## Recall on deliberately vulnerable apps\n")
    print("| App | Found | Known issues | Recall |" + (" Baseline |" if a.baseline else ""))
    print("|---|---|---|---|" + ("---|" if a.baseline else ""))
    cur = recall(gt, results)
    base = recall(gt, a.baseline) if a.baseline else {}
    tf = tt = bf = 0
    for app, (found, total, _) in cur.items():
        tf += found
        tt += total
        extra = ""
        if a.baseline and app in base:
            bf += base[app][0]
            extra = " %d/%d |" % (base[app][0], base[app][1])
        print("| %s | %d | %d | %.0f%% |%s" % (app, found, total, 100.0 * found / total, extra))
    if tt:
        extra = " %d/%d (%.0f%%) |" % (bf, tt, 100.0 * bf / tt) if a.baseline else ""
        print("| **All** | **%d** | **%d** | **%.0f%%** |%s" % (tf, tt, 100.0 * tf / tt, extra))
    for app, (_, _, missed) in cur.items():
        for it in missed:
            print("- missed in %s: #%s %s" % (app, it["id"], it["title"]))

    print("\n## Precision on real wallet apps (Security, Medium and higher)\n")
    print("| App | True positives | False positives | Precision | Unlabelled |")
    print("|---|---|---|---|---|")
    ptp = pfp = 0
    prec = precision(labels, results)
    for app, (tp, fp, unl, _) in prec.items():
        ptp += tp
        pfp += fp
        p = 100.0 * tp / (tp + fp) if tp + fp else 100.0
        print("| %s | %d | %d | %.0f%% | %d |" % (app, tp, fp, p, len(unl)))
    if ptp + pfp:
        print("| **All** | **%d** | **%d** | **%.0f%%** | |" % (ptp, pfp, 100.0 * ptp / (ptp + pfp)))
    for app, (_, _, unl, fps) in prec.items():
        for k, why in fps:
            print("- FP in %s: %s (%s)" % (app, k, why))
        for k in unl:
            print("- unlabelled in %s: %s" % (app, k))

    apps = sorted(set(gt) | set(k for k in labels if not k.startswith("_")))
    print("\n## Finding counts\n")
    print("| App | Total | Critical | High | Medium | Low |" + (" Baseline total |" if a.baseline else ""))
    print("|---|---|---|---|---|---|" + ("---|" if a.baseline else ""))
    c = counts(results, apps)
    bc = counts(a.baseline, apps) if a.baseline else {}
    for app in apps:
        if app not in c:
            continue
        n, s = c[app]
        extra = " %d |" % bc[app][0] if app in bc else (" |" if a.baseline else "")
        print("| %s | %d | %d | %d | %d | %d |%s" % (app, n, s["Critical"], s["High"], s["Medium"], s["Low"], extra))

    if tt and tf / tt < a.min_recall:
        print("\nRecall %.2f is below --min-recall %.2f" % (tf / tt, a.min_recall), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
