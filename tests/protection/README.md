# Protection test APKs

`apk/*.apk` are builds of the small, deliberately vulnerable app in `src/` (package `com.example.shieldpay`).
They are unsigned and cannot be installed. Only the manifest and `classes.dex` are inside.

- `plain.apk`: javac + D8.
- `r8.apk`: javac + R8 with `rules.pro`. `r8.mapping` is its mapping file.
- `enc.apk`: as `r8.apk`, with every string literal replaced by a call to a small XOR decoder.
- `packed.apk`: the same manifest, but the only class is `stub/`. It holds no app code.

Tools used: R8 8.5.35, Android 6.0 `android.jar`, `aapt package`.
