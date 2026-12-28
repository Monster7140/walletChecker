# WalletChecker

Offline security and code-quality analyzer for **Android payment / wallet / banking apps**.
Built with **Qt 5.9+ (Qt Quick Controls 2, Material dark theme)**, targeting **Windows 64-bit (MinGW-w64)**.

- **Import** an Android Studio source folder, a `.zip` of the sources (also `.xapk` / `.apks`), or an
  **`.apk` / `.aab`**. APKs are decompiled offline with the bundled jadx.
- **Analyze** with a deterministic rule engine: 107 payment-focused rules plus structural
  `AndroidManifest.xml` checks, mapped to **OWASP MASVS v2** and **CWE**. A data-flow engine follows
  untrusted input (intents, deep links, providers, JavaScript bridges) and secrets (passwords, PINs,
  OTPs, tokens) through variables, method calls and other files to the place they are misused, and
  shows that path with each finding.
- **Review** findings grouped by severity (Critical, High, Medium, Low, Info) in an editor-style view:
  syntax-highlighted source with the offending lines marked, an explanation, a one-click line fix
  (shown as a diff), and a secure reference implementation.
- **Local AI review.** A bundled code model (llama.cpp) confirms each finding (true or false positive),
  explains the risk and rewrites the flagged code. The proposed change is shown as a diff that you can
  copy, or apply to the file (a `.orig` backup is kept).
- **Hardware check.** At start-up the app measures RAM and GPU memory, then picks the best bundled
  model and its GPU offload settings automatically.
- **Export** PDF, HTML or JSON reports.
- **Fully offline at runtime.** Nothing leaves the machine.

![Results](docs/screenshots/results.png)

## Download (complete offline build, Windows 64-bit)

**One link, everything:** download
[**Download-WalletChecker.cmd**](https://github.com/Monster7140/walletChecker/releases/latest/download/Download-WalletChecker.cmd)
(a few KB) and double-click it. It downloads the app with the JRE, jadx and llama.cpp plus both AI models
(about 24 GB), checks every file's SHA-256, joins the model parts, and creates a desktop shortcut. Press
Enter to get everything, or pick one model or none. If the download is interrupted, run it again and it
continues where it stopped. You need about 50 GB of free space while it installs; the finished folder is
about 25 GB. Your browser or Windows may ask you to confirm before running a downloaded `.cmd` file.

GitHub only allows release files below 2 GiB, so a single 24 GB file cannot be hosted on GitHub. That is
why the script fetches the pieces for you. To download them by hand instead, everything is on the
[latest release](https://github.com/Monster7140/walletChecker/releases/latest):

| What | Download | Size |
|---|---|---|
| **App** (required): WalletChecker.exe, Qt runtime, rules, **Java 17 runtime (JRE)**, **jadx**, llama.cpp (CUDA, Vulkan, CPU) | [WalletChecker-win64-full.zip](https://github.com/Monster7140/walletChecker/releases/latest/download/WalletChecker-win64-full.zip) | about 1 GB |
| **AI model, best** (24 GB+ RAM, 8 GB+ GPU): Qwen3-Coder 30B-A3B Q4_K_M, 10 parts | [001](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.001) · [002](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.002) · [003](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.003) · [004](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.004) · [005](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.005) · [006](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.006) · [007](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.007) · [008](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.008) · [009](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.009) · [010](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.010) | 18.6 GB |
| **AI model, fallback** (weaker PCs): Qwen2.5-Coder 7B Q4_K_M, 3 parts | [001](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf.001) · [002](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf.002) · [003](https://github.com/Monster7140/walletChecker/releases/latest/download/Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf.003) | 4.7 GB |
| Checksums | [SHA256SUMS.txt](https://github.com/Monster7140/walletChecker/releases/latest/download/SHA256SUMS.txt) | |

GitHub limits each release file to 2 GiB, which is why the models come in parts. To install:

1. Extract `WalletChecker-win64-full.zip`, for example to `C:\WalletChecker`.
2. Download all parts of one model (or both) plus `SHA256SUMS.txt` into `C:\WalletChecker\models\`.
3. Double-click `models\join-models.cmd`. It joins the parts into the `.gguf` file, checks its SHA-256 and
   deletes the parts. It needs free disk space for about twice the model size while it runs.
4. Start `WalletChecker.exe`. Settings → *This PC* shows the model it picked.

If you prefer one file per model, download it straight from Hugging Face into the `models` folder
instead of the parts (same file, no joining): [Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf](https://huggingface.co/unsloth/Qwen3-Coder-30B-A3B-Instruct-GGUF/resolve/main/Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf),
[Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf](https://huggingface.co/bartowski/Qwen2.5-Coder-7B-Instruct-GGUF/resolve/main/Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf).
The app is not code-signed, so Windows SmartScreen may warn on first start: *More info* → *Run anyway*.

The release is built by [`.github/workflows/release.yml`](.github/workflows/release.yml): push a tag
(`git tag v1.0.1 && git push origin v1.0.1`) or run it from the Actions tab to publish a new one.

## Full offline setup, step by step

This takes you from the downloads to a working app on a PC with no internet, including merging the
model parts and where every file goes. Part A uses the prebuilt app. Part B builds it yourself from source
with Qt and MinGW 64-bit.

### A. Run the prebuilt app offline

**On a PC with internet**

1. Download [Download-WalletChecker.cmd](https://github.com/Monster7140/walletChecker/releases/latest/download/Download-WalletChecker.cmd)
   into an empty folder, e.g. `D:\WC`, and double-click it. Press Enter to get the app and both models.
   It downloads the app zip and all model parts, checks them, **merges the parts into the `.gguf` files and
   puts them in `WalletChecker\models\`** for you. When it says *Done*, skip to step 4.
2. *(Only if you download by hand instead of using the script.)* From the
   [latest release](https://github.com/Monster7140/walletChecker/releases/latest) download
   `WalletChecker-win64-full.zip`, `SHA256SUMS.txt` and every `.gguf.001`, `.002`, … part. Extract the zip
   (right-click → *Extract All*) to `D:\WC`, so you get `D:\WC\WalletChecker\WalletChecker.exe`.
3. *(By hand only.)* Move all the parts and `SHA256SUMS.txt` into `D:\WC\WalletChecker\models\` and
   double-click `models\join-models.cmd`. It merges the parts in order into one `.gguf` file per model,
   checks the SHA-256 and deletes the parts. Without the script, the same merge in a Command Prompt is:
   ```bat
   cd /d D:\WC\WalletChecker\models
   copy /b Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.0* Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf
   copy /b Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf.0* Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf
   certutil -hashfile Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf SHA256
   ```
   Compare the `certutil` result with the line for that file in `SHA256SUMS.txt`, then delete the parts.
4. Check that the folder looks like this:
   ```
   WalletChecker\
     WalletChecker.exe, Qt5*.dll, platforms\, qml\ ...   app + Qt runtime
     rules\rules.json
     models\models.json
     models\Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf     merged model (18.6 GB)
     models\Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf        merged model (4.7 GB)
     tools\jre\bin\java.exe                              Java 17 for jadx
     tools\jadx\lib\jadx-*.jar                           APK decompiler
     tools\llama-cuda\, tools\llama-vulkan\, tools\llama-cpu\   llama-server.exe builds
   ```

**Move it to the offline PC**

5. Copy the whole `WalletChecker` folder (about 25 GB) to the offline PC with a USB disk, e.g. to
   `C:\WalletChecker`. Use an exFAT or NTFS disk: FAT32 cannot hold files over 4 GB.
6. Double-click `WalletChecker.exe` (*More info* → *Run anyway* if SmartScreen asks). Settings → *This PC*
   shows the detected RAM and GPU, the model it picked and the llama.cpp build. Import an APK to check
   that jadx works, and open a finding's AI tab to check the model. Nothing uses the internet.

### B. Build from source on the offline PC

You need the same downloads as in part A (the merged models and the app zip, which carries the JRE,
jadx and llama.cpp), plus the repository and Qt.

**On a PC with internet**

1. Do part A steps 1 to 4 to get `D:\WC\WalletChecker` with merged models.
2. Download the repository: *Code* → *Download ZIP* on GitHub (or `git clone`), and extract it to
   `D:\WC\walletChecker-src`.
3. Download the Qt online installer from qt.io and use it to get an offline copy: install **Qt 5.12.12 →
   MinGW 7.3.0 64-bit** and **Developer and Designer Tools → MinGW 7.3.0 64-bit** to `C:\Qt` on this PC,
   then copy the whole `C:\Qt` folder. (Qt 5.9's own installers only include 32-bit MinGW; see
   [Build](#build-windows-64-bit).)

**On the offline PC**

4. Copy `C:\Qt` to the same path, `C:\Qt`, and the source folder to e.g. `C:\src\walletChecker`.
5. Put the tools and models where the build expects them, inside the source folder:
   ```bat
   xcopy /e /i D:\WC\WalletChecker\tools  C:\src\walletChecker\tools
   copy D:\WC\WalletChecker\models\*.gguf C:\src\walletChecker\models\
   ```
   You now have `tools\jre`, `tools\jadx`, `tools\llama-*` and `models\*.gguf` next to `WalletChecker.pro`.
6. Build and package (PowerShell, in `C:\src\walletChecker`):
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\tools\deploy_windows.ps1 `
       -QtDir C:\Qt\5.12.12\mingw73_64 -MinGWDir C:\Qt\Tools\mingw730_64
   ```
   It first prints an *Offline bundle check* (JRE, jadx, llama-server, model: all must say OK), then runs
   qmake, mingw32-make and windeployqt and copies everything into `dist\WalletChecker\`.
   Or open `WalletChecker.pro` in Qt Creator with the *Desktop Qt 5.12.12 MinGW 64-bit* kit and build:
   the app finds `tools\` and `models\` from the build folder.
7. Run `dist\WalletChecker\WalletChecker.exe` and check Settings → *This PC* as in part A, step 6.
   `dist\WalletChecker` is a complete offline copy that you can move to any 64-bit Windows PC.

## How accuracy is achieved

| Layer | Job | Why |
|---|---|---|
| Rule engine (`rules/rules.json`) | **Finds** issues | Deterministic and reproducible. Every rule has excludes and file/project gates to keep false positives low, and is regression-tested (`tests/`). |
| Data-flow engine (C++, `src/DataFlow.cpp`) | **Connects** sources to sinks | Catches issues that no single line shows, such as a deep-link parameter that reaches `loadUrl` or SQL two files later. Each finding carries the path it followed. |
| Manifest analyzer (C++) | Exported components, backup, debuggable, SDK levels, permissions, deep links | Needs real XML parsing, not regex. |
| Local LLM | **Verifies and fixes** one finding at a time | Each prompt contains the rule description and a verified secure reference fix, so the model does not have to "know" the fix by itself. |

The model is used **without fine-tuning**: a good fix depends far more on the grounded prompt (the rule plus a
verified reference fix) than on training. It never decides on its own what is a vulnerability. That is
the rule engine's job.

## Bundled models and automatic selection

`models/models.json` lists the models the app can ship. At start-up `HardwareProbe` reads RAM
(`GlobalMemoryStatusEx`) and GPU memory (`nvidia-smi`, falling back to DXGI for AMD and Intel). `ModelSelector`
then picks the highest-tier model that is installed and fits, and computes the llama.cpp offload arguments:

| PC | Model picked | Offload |
|---|---|---|
| 32 GB RAM, 12 GB NVIDIA (target PC) | **Qwen3-Coder 30B-A3B Instruct Q4_K_M** (18.6 GB, mixture-of-experts) | `-ngl 999 --n-cpu-moe 21`: attention plus 27 of 48 expert layers on the GPU, the rest in RAM |
| 16 GB RAM, 8 GB GPU | Qwen2.5-Coder 7B Instruct Q4_K_M | entirely on the GPU |
| 8 GB RAM, no GPU | Qwen2.5-Coder 3B Instruct Q4_K_M | CPU |

The matching llama.cpp build is picked as well: `tools/llama-cuda` for NVIDIA, `tools/llama-vulkan` for
AMD or Intel, `tools/llama-cpu` otherwise. Settings → *This PC* shows the detected hardware, the chosen
model, the reason for the choice and the exact launch arguments. You can turn off automatic mode to pick
a model by hand.

## Build (Windows, 64-bit)

> **Important: Qt 5.9 and 64-bit MinGW.** The official Qt 5.9 installers only include a **32-bit** MinGW
> kit (`mingw53_32`). For a 64-bit build you have two options:
> 1. Use a Qt 5.9 that you built yourself with MinGW-w64 (x86_64), or
> 2. Use Qt **5.12 – 5.15** with the `mingw73_64` / `mingw81_64` kit.
>
> The code only uses Qt 5.9 APIs and ES5-only QML (`QtQuick 2.9`, `QtQuick.Controls 2.2`), so it builds
> unchanged on 5.9 through 5.15. It was compiled and tested here with Qt 5.15 on Linux.

Required Qt modules: `core gui qml quick quickcontrols2 network concurrent`, plus the QML modules
`QtQuick.Dialogs`, `QtQuick.Controls` (1.x, used by the Dialogs fallback) and `QtQuick.Layouts`.

```powershell
# 1. One time, on a PC with internet: JRE + jadx + llama.cpp (CUDA/Vulkan/CPU) + models
.\tools\fetch_tools.ps1                       # default models: 30B-A3B + 7B fallback (~23 GB)
#    .\tools\fetch_tools.ps1 -Models all      # also 14B and 3B

# 2. Build and assemble dist\WalletChecker\ (exe + Qt DLLs + tools + models)
.\tools\deploy_windows.ps1 -QtDir C:\Qt\5.12.12\mingw73_64 -MinGWDir C:\Qt\Tools\mingw730_64

# 3. Optional: installer (Inno Setup 6, split into several files because the models are large)
.\tools\deploy_windows.ps1 -QtDir ... -MinGWDir ... -Installer
```

### Building on a PC with no internet

The build itself never uses the network. It is plain qmake + MinGW: there is no CMake FetchContent,
no package manager and no submodule to download. The only third-party C code (miniz, for ZIP files)
is already in `third_party/`. llama.cpp, the JRE and jadx are not compiled: they are prebuilt
Windows programs that the app starts as separate processes, so the offline PC only needs Qt + MinGW.

1. **On any PC with internet** (it does not need Qt), clone or copy the repository and run:
   ```powershell
   .\tools\fetch_tools.ps1 -Bundle
   ```
   This downloads the JRE, jadx, llama.cpp (CUDA, Vulkan and CPU builds) and the models, and packs
   them into `walletchecker-offline-bundle.tar` (about 23 GB with the default models).
2. **Copy** the repository folder and `walletchecker-offline-bundle.tar` to the offline PC (USB disk).
3. **On the offline PC**, in the repository folder:
   ```powershell
   tar -xf walletchecker-offline-bundle.tar        # tar.exe is built into Windows 10/11
   .\tools\deploy_windows.ps1 -QtDir C:\Qt\5.12.12\mingw73_64 -MinGWDir C:\Qt\Tools\mingw730_64
   ```
   The script first prints an "Offline bundle check" (JRE, jadx, llama-server, model). Then it runs
   qmake, mingw32-make and windeployqt, and copies everything into `dist\WalletChecker\`.
   For `-Installer`, install Inno Setup 6 on the offline PC from its offline installer first.

You can also open `WalletChecker.pro` in Qt Creator on the offline PC and build with the MinGW 64-bit
kit. Once the bundle is extracted, the app finds `tools\` and `models\` from the shadow build folder.

After `deploy_windows.ps1` finishes, the `dist\WalletChecker` folder runs on any 64-bit Windows PC with no internet connection.
Developers can also open `WalletChecker.pro` in Qt Creator. The app looks for `tools/`, `models/` and
`rules/` next to the exe and up to two folders above it, so running from a shadow build directory works.

## Command line / CI

```
WalletChecker.exe --scan app-release.apk --pdf report.pdf --json report.json --fail-on high
WalletChecker.exe --scan C:\src\MyWallet --ai-verify high --html report.html
```

`--fail-on <severity>` exits with code 2 when a finding at that severity or higher exists, and with code 3
when there is none but the app is packed, because its code could not be checked.
`--mapping <file>` applies a ProGuard/R8 `mapping.txt` (see below).
`--ai-verify <severity>` asks the local model to confirm findings at that severity or higher and adds its
review to the reports.

## Protected apps (ProGuard/R8, encrypted strings, packers)

For APK and AAB files the app reports how the package is protected, in the results page, the command line
and every report format. For your own app, scanning the source project always gives the best result.

| Protection | How it is recognised | What you get |
|---|---|---|
| ProGuard / R8 renaming | most classes have 1-3 letter names | Nearly all rules work. Findings in renamed libraries are marked *likely library* when they can be told apart. |
| R8 with its `mapping.txt` | the file is next to the APK | Original names are restored while decompiling, so the result is close to a source scan. |
| Encrypted strings | many unreadable text values passed to a decoder | Results are marked **incomplete**. Issues that depend on text (keys, URLs, log messages) can be missed. |
| Packed app | manifest components have no class in the APK | Results are marked **incomplete** and no score is given: only manifest, layouts and resources were checked. |

WalletChecker does not unpack apps or decrypt strings. Scan the APK from before the protection step instead.
Known protectors (Jiagu, Legu, Bangcle/SecNeo, Ijiami, DexProtector, AppSealing and others) are named from the
files they leave in the APK. For packed apps and encrypted strings, "the app has no root detection / pinning"
style findings are left out, since hidden code cannot show that.

`mapping.txt` is found automatically when it is in the APK's folder as `<apk name>.mapping.txt`,
`<apk name>-mapping.txt` or `mapping.txt`. It must come from the same build (Android Studio writes it to
`app/build/outputs/mapping/release/`).

## Rules

`rules/rules.json` is loaded from next to the exe (falling back to the built-in copy), so rules can be
added or tuned without rebuilding. Settings → *Reload rules* picks up changes. Each rule has:

```jsonc
{
  "id": "CRYPTO-ECB-MODE", "title": "...", "severity": "high", "category": "Security",
  "masvs": "MASVS-CRYPTO-1", "cwe": "CWE-327", "confidence": "high",
  "scope": "line | file | project",
  "languages": ["java", "kotlin"],
  "pattern": "regex or [regex, ...]",        // PCRE (QRegularExpression); arrays are OR-ed
  "multiline": false,                         // match across lines
  "exclude": "regex",                         // skip if the line / matched text matches
  "fileRequires": "regex", "fileExcludes": "regex",
  "projectRequires": "regex", "projectAbsent": "regex",   // project scope: report when nothing matches
  "pathInclude": "regex", "pathExclude": "regex", "maxPerFile": 0,
  "flow": { "kinds": ["untrusted"], "sink": "regex", "args": [0] },   // data-flow sink (see settings.flow)
  "stripStrings": false, "contextRequires": "regex", "contextExcludes": "regex", "contextLines": 3,
  "autofix": { "find": "regex", "replace": "text with \\1" },  // one-line suggested change
  "fix": { "java": "...", "kotlin": "...", "xml": "...", "gradle": "...", "any": "..." },
  "description": "...", "recommendation": "..."
}
```

Coverage: cryptography (ECB, static IV, hard-coded keys, weak algorithms, insecure random, PBKDF2
iterations, short RSA keys); network (trust-all TrustManagers, hostname verifiers, cleartext, weak TLS,
network-security-config, missing pinning); WebView (SSL proceed, JS bridges, file access, mixed content,
debugging, intent URLs); storage (plain SharedPreferences, world-readable files, external storage, SQL
injection, clipboard); logging of secrets; hard-coded secrets (generic, Stripe/AWS/Braintree/private
keys, JWTs, `strings.xml`); IPC (mutable PendingIntents, intent redirection, receivers, dynamic code);
FLAG_SECURE and keyboard caching on payment screens; biometrics without a CryptoObject; root, tamper and
debugger detection; Gradle (release debuggable or not minified, SDK levels, signing secrets, vulnerable
libraries); and payment-correctness quality rules (money stored in float/double, `new BigDecimal(double)`,
`divide()` without rounding, `BigDecimal.equals`, locale-dependent amount formatting, empty catch blocks,
`==` on strings, and more).

Third-party library packages in decompiled APKs (androidx, OkHttp, Stripe SDK, …) are skipped through
`settings.ignorePaths`, so findings stay focused on the app's own code.

## Tests

```
python tests/run_tests.py path\to\WalletChecker.exe
```

- `tests/fixtures/vulnpay`: an intentionally vulnerable payment app. All 52 expected rules must fire,
  4 data flows (one of them across two files) must be reported with their path, and the known traps (commented-out code, a signing-config `release {}` block, a correctly masked CVV
  field) must not.
- `tests/fixtures/safepay`: a hardened payment app. No Critical, High or Medium finding is allowed.

```
python tests/protection/run_protection_tests.py path\to\WalletChecker.exe
```

- `tests/protection`: one small app as a plain, R8, string-encrypted and packed APK. Checks the detection, the
  "incomplete" warnings, the missing score and `mapping.txt`. Needs jadx and Java.

### Benchmark

`tests/benchmark/` measures the scanner on 6 deliberately vulnerable apps (OVAA, InsecureBankv2, DIVA,
Allsafe, Sieve, MASTG playground) and 4 real open-source wallets (bitcoin-wallet, Mifos Mobile, Mifos
Mobile Wallet, Unstoppable Wallet), pinned to exact commits:

```
sh tests/benchmark/fetch_corpus.sh corpus          # once, online
python tests/benchmark/score.py --exe path/to/WalletChecker.exe --corpus corpus --out results
```

Current result: all 120 documented issues in the vulnerable apps found (the previous release found 60),
and 50 of 54 reviewed Security findings on the real wallets are real issues (93% precision). Details,
the remaining false positives and known gaps are in [docs/benchmark.md](docs/benchmark.md).

## Project layout

```
src/            C++ core: RuleEngine, DataFlow (taint tracking), ManifestAnalyzer, Scanner (parallel), ProjectImporter (zip/jadx),
                ZipExtractor (miniz, zip-slip and zip-bomb safe), LlmClient (llama-server process + streaming),
                HardwareProbe + ModelSelector, ReportExporter (PDF/HTML/JSON), AnalysisController (QML API)
qml/            Material UI: HomePage, ResultsPage, FindingDetail (code view, diff, AI tab), SettingsPage
rules/          rules.json
models/         models.json (bundled model catalog) + *.gguf (not in git)
tools/          fetch_tools.ps1, deploy_windows.ps1, mirror_models.py + join_models.ps1 (release model parts)
                (+ downloaded jre/jadx/llama-* , not in git)
installer/      Inno Setup script
tests/          rule regression tests, fixtures and the benchmark (ground truth, labels, scoring)
third_party/    miniz (MIT)
```

## Limitations

- This is static analysis. It cannot prove that no vulnerabilities exist. Server-side issues, runtime
  behaviour and obfuscated native code are out of scope, and medium/low-confidence findings deserve a
  manual look.
- Data flow is tracked inside a file and across files through uniquely named methods. It does not
  follow values through fields of other classes, collections, callbacks, Rx/Flow streams or
  dependency injection, so some flows in large apps are only caught by the line rules or not at all.
- Decompiled code (from APKs) is approximate. Use the AI review to discard false positives, and apply
  fixes in the original source project.
- The AI layer has been tested end to end with a mock llama.cpp server (streaming, verdict parsing, diff
  and apply). Output quality with real models depends on the model you bundle.

More screenshots: [home](docs/screenshots/home.png), [hardware check](docs/screenshots/hardware.png),
[PDF report](docs/screenshots/pdf-report.png). `tests/mock_llama_server.py` is a stand-in for
`llama-server` (copy it to `tools/llama/llama-server`) that lets you test the AI flow without a model.
