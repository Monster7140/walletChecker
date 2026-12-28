# Benchmark

This page records how WalletChecker was measured, what changed to close the gaps, and what it still
misses. Reproduce it with:

```
sh tests/benchmark/fetch_corpus.sh corpus
python tests/benchmark/score.py --exe build/WalletChecker --corpus corpus --out results [--baseline old-results]
```

## Corpus

| App | Kind | Commit |
|---|---|---|
| [OVAA](https://github.com/oversecured/ovaa) | deliberately vulnerable, 48 documented issues | 78e4de8 |
| [InsecureBankv2](https://github.com/dineshshetty/Android-InsecureBankv2) | deliberately vulnerable banking app | 3c8cc3a |
| [DIVA](https://github.com/payatu/diva-android) | deliberately vulnerable | 2bb63b5 |
| [Allsafe](https://github.com/t0thkr1s/allsafe-android) | deliberately vulnerable | c732915 |
| [Sieve](https://github.com/WithSecureLabs/sieve) | deliberately vulnerable password manager | 7e891c1 |
| [MASTG Hacking Playground](https://github.com/OWASP/MASTG-Hacking-Playground) | deliberately vulnerable | db219a1 |
| [bitcoin-wallet](https://github.com/schildbach/bitcoin-wallet) | real wallet | dcc3b20 |
| [Mifos Mobile](https://github.com/openMF/mifos-mobile) | real banking app (Kotlin Multiplatform) | 52cb1a8 |
| [Mifos Mobile Wallet](https://github.com/openMF/mobile-wallet) | real wallet (Kotlin Multiplatform) | aadd061 |
| [Unstoppable Wallet](https://github.com/horizontalsystems/unstoppable-wallet-android) | real multi-chain wallet | 61104a4 |

`ground_truth.json` lists each vulnerable app's documented issues (from its README, walkthrough or
challenge list) with the files involved and the rules that should report them. Issues a static scanner
cannot see (server-side bugs, runtime-only tricks such as Frida challenges, memory dumps) are listed under
`outOfScope` and are not counted. `labels.json` holds a manual true/false-positive verdict for every
Security finding rated Medium or higher on the four real apps.

**How to read the numbers.** The ground truth was written for this work and the rules were improved on
this same corpus, so 100% recall is a score on known material, not a promise for an unseen app. The
real-wallet precision is closer to what you can expect elsewhere. New apps should be added to the corpus
before rules are tuned for them.

## Results (rules 2026.12.2, baseline = previous release 2026.12.1)

### Recall on deliberately vulnerable apps

| App | Found | Known issues | Recall | Baseline |
|---|---|---|---|---|
| ovaa | 48 | 48 | 100% | 12/48 |
| Android-InsecureBankv2 | 19 | 19 | 100% | 13/19 |
| diva-android | 13 | 13 | 100% | 6/13 |
| allsafe-android | 16 | 16 | 100% | 11/16 |
| sieve | 9 | 9 | 100% | 6/9 |
| MASTG-Hacking-Playground | 15 | 15 | 100% | 12/15 |
| **All** | **120** | **120** | **100%** | 60/120 (50%) |

### Precision on real wallet apps (Security, Medium and higher)

| App | True positives | False positives | Precision | Unlabelled |
|---|---|---|---|---|
| bitcoin-wallet | 30 | 4 | 88% | 0 |
| mifos-mobile | 7 | 0 | 100% | 0 |
| mobile-wallet | 2 | 0 | 100% | 0 |
| unstoppable-wallet-android | 11 | 0 | 100% | 0 |
| **All** | **50** | **4** | **93%** | |
- FP in bitcoin-wallet: IPC-UNSAFE-DESERIALIZATION wallet/src/de/schildbach/wallet/service/BlockchainState.java:53 (extra is read from the app's own local broadcast or a non-exported activity; no other app can supply it)
- FP in bitcoin-wallet: IPC-UNSAFE-DESERIALIZATION wallet/src/de/schildbach/wallet/service/BlockchainState.java:57 (extra is read from the app's own local broadcast or a non-exported activity; no other app can supply it)
- FP in bitcoin-wallet: IPC-UNSAFE-DESERIALIZATION wallet/src/de/schildbach/wallet/ui/RequestCoinsFragment.java:120 (extra is read from the app's own local broadcast or a non-exported activity; no other app can supply it)
- FP in bitcoin-wallet: IPC-UNSAFE-DESERIALIZATION wallet/src/de/schildbach/wallet/ui/send/SweepWalletFragment.java:163 (extra is read from the app's own local broadcast or a non-exported activity; no other app can supply it)

### Finding counts

| App | Total | Critical | High | Medium | Low | Baseline total |
|---|---|---|---|---|---|---|
| Android-InsecureBankv2 | 85 | 3 | 21 | 27 | 33 | 67 |
| MASTG-Hacking-Playground | 81 | 0 | 21 | 24 | 35 | 73 |
| allsafe-android | 54 | 4 | 14 | 23 | 12 | 39 |
| bitcoin-wallet | 59 | 1 | 3 | 33 | 21 | 59 |
| diva-android | 43 | 1 | 10 | 22 | 9 | 36 |
| mifos-mobile | 96 | 0 | 2 | 76 | 17 | 240 |
| mobile-wallet | 66 | 0 | 1 | 55 | 10 | 125 |
| ovaa | 233 | 17 | 102 | 86 | 27 | 115 |
| sieve | 40 | 2 | 14 | 12 | 11 | 29 |
| unstoppable-wallet-android | 46 | 0 | 5 | 32 | 8 | 84 |

## What changed

- **Data-flow engine** (`src/DataFlow.cpp`). Follows values from sources (intent extras, deep-link URIs,
  `onActivityResult`/`onNewIntent` parameters, ContentProvider arguments, `@JavascriptInterface` and AIDL
  parameters, user input) and from sensitively named variables (password, PIN, CVV, OTP, mnemonic, seed,
  qualified tokens) through assignments, string building, `put*/append` into objects, and calls to
  methods in the same file. Sanitizers (type parsing, allow-list checks, hashing, encryption) stop a flow.
  Constants are tracked too, so a key or IV defined in one place and used in `SecretKeySpec` elsewhere is
  found.
- **Cross-file flows.** The scanner first summarises every file's methods, then binds tainted arguments
  to the one method in the project with that name and arity (two hops). Ambiguous names are skipped
  rather than guessed.
- **Each data-flow finding shows its path**, for example
  `.getQueryParameter( (line 26) → orderId → find() in DeepLinkActivity.java:27 → parameter orderRef → rawQuery(`,
  in the app, the PDF report and the AI prompt.
- **32 new rules**: hard-coded backdoor credentials, sensitive SMS and broadcasts, Base64/XOR used as
  encryption, command injection, untrusted code loading, path traversal, provider SQL injection, static
  salts, file URLs in WebViews, untrusted intent targets, confused-deputy calls, unsafe deserialization,
  secrets in URLs, insecure Bluetooth, local servers, weak host checks, secret dialer codes, credentials
  in SQLite and files, unsafe native C functions and native secrets, and more.
- **False-positive work on the real wallets**: test, sample, benchmark, build-logic and vendored code are
  skipped; Compose `@Preview` data is ignored; receivers that only listen to protected system broadcasts
  (boot, package replaced, app widgets) are not reported as exported; library-module manifests no longer
  raise app-level manifest findings; many rules gained context checks. Finding counts on Mifos Mobile fell
  from 240 to 96, Mifos Wallet from 125 to 66 and Unstoppable from 84 to 46 with no real issue lost.

## Known gaps

- **Deserialization on non-exported components.** The 4 remaining false positives are
  `getSerializableExtra` calls in bitcoin-wallet whose intents come only from the app itself. The rule does
  not yet check whether the receiving component is exported.
- **Flows the engine does not follow**: fields of other classes, collections, lambdas and callbacks,
  Rx/Coroutines Flow streams, dependency injection, and methods whose name and arity are shared by several
  files. Those flows are found only when a line rule matches the sink.
- **Runtime and server issues** (weak server checks, business-logic flaws, anything that needs the app
  running) are out of scope for static analysis.
- **Protected APKs.** The tables above are source scans. See the next section for APKs.

## Protected APKs (rules 2026.12.3)

The debug APKs shipped in the InsecureBankv2 and MASTG Java app repositories were processed with R8 8.5, with
a simple string encryption plus R8, and with their code moved out as a packer does. 31 documented issues apply
(19 + 12). An issue also counts when R8 moved the affected code into another class.

| APK | Before | Now | Reported as |
|---|---|---|---|
| Unprotected | 30/31 | 31/31 | not protected |
| R8 | 27/31 | 29/31 | obfuscated |
| R8 with `mapping.txt` | n/a | 31/31 | names restored |
| Encrypted strings + R8 | 21/31 | 20/31 | incomplete |
| Packed | 8/31 | 7/31 | incomplete, no score |

The last two rows fell by one because "no tamper check" is no longer claimed when the code is hidden.

Of 96 findings in renamed library code in the two R8 APKs, 34 were marked *likely library*. No finding in the
apps' own code was marked. With `mapping.txt` the library filter works normally.

String encryption and packing were imitated for this test. Commercial products were not tested. The two R8
improvements were written after looking at these same apps, so expect less on others.
