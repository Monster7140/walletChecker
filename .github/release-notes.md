Complete offline download of WalletChecker for 64-bit Windows: the app, the Java runtime, jadx, the
llama.cpp AI engine and the AI models. After downloading, nothing needs the internet.

### 1. The app (required)
Download **WalletChecker-win64-full.zip** and extract it, for example to `C:\WalletChecker`.
It contains WalletChecker.exe with the Qt runtime, the rules, the Java 17 runtime (JRE), jadx and
llama.cpp (CUDA, Vulkan and CPU builds). Without a model the app still scans; only the AI review is off.

### 2. The AI model (for the AI review)
GitHub limits each release file to 2 GiB, so each model is split into numbered parts.

| Model | For | Size | Files |
|---|---|---|---|
| Qwen3-Coder 30B-A3B Q4_K_M | 24 GB+ RAM with an 8 GB+ GPU (best) | 18.6 GB | `Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.001` to `.010` |
| Qwen2.5-Coder 7B Q4_K_M | weaker PCs (fallback) | 4.7 GB | `Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf.001` to `.003` |

1. Download every part of the model you want, plus `SHA256SUMS.txt`, into `WalletChecker\models\`.
2. Double-click `WalletChecker\models\join-models.cmd`. It joins the parts, checks the SHA-256 and
   deletes the parts. Joining needs free space for about twice the model size.
3. Start WalletChecker.exe. Settings, *This PC* shows which model it picked.

Windows may show a SmartScreen warning because the exe is not code-signed: choose *More info*, *Run anyway*.
