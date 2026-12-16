<#
.SYNOPSIS
  Builds WalletChecker with Qt (MinGW 64-bit) and assembles a self-contained, fully offline
  distribution folder:  dist\WalletChecker\
     WalletChecker.exe + Qt DLLs/QML (windeployqt)
     rules\rules.json            editable rule set
     models\models.json + *.gguf bundled local AI models
     tools\jre, tools\jadx       offline APK decompiler
     tools\llama-cuda|vulkan|cpu local AI engine builds (app picks one for the GPU at runtime)
  Optionally compiles an installer with Inno Setup (installer\WalletChecker.iss).

  This script never touches the network: it only runs qmake, mingw32-make, windeployqt and copies
  files, so it works on a PC with no internet connection. Prepare tools\ and models\ beforehand with
  fetch_tools.ps1 -Bundle on any online PC and extract the bundle into the repository folder.

.EXAMPLE
  # once, on an online PC: download tools + models and pack them (copy the .tar to the offline PC)
  .\tools\fetch_tools.ps1 -Bundle
  # on the offline PC, in the repository folder:
  tar -xf walletchecker-offline-bundle.tar
  # once: download tools + models (needs internet)
  .\tools\fetch_tools.ps1
  # build + package
  .\tools\deploy_windows.ps1 -QtDir C:\Qt\5.9.9\mingw73_64 -MinGWDir C:\Qt\Tools\mingw730_64
#>
param(
    [Parameter(Mandatory = $true)][string]$QtDir,      # folder that contains bin\qmake.exe
    [string]$MinGWDir = "",                            # folder that contains bin\mingw32-make.exe and g++.exe
    [string]$OutDir = (Join-Path (Resolve-Path "$PSScriptRoot\..").Path "dist\WalletChecker"),
    [switch]$Installer
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot\..").Path
$env:PATH = "$QtDir\bin;" + $(if ($MinGWDir) { "$MinGWDir\bin;" } else { "" }) + $env:PATH

# ------------------------------------------------------------------ offline pre-flight check
Write-Host "Offline bundle check:"
$have = @{
    "tools\jre (Java for jadx)"   = Test-Path (Join-Path $root "tools\jre\bin\java.exe")
    "tools\jadx (APK decompiler)" = [bool](Get-ChildItem (Join-Path $root "tools\jadx") -Recurse -Filter "jadx-*.jar" -ErrorAction SilentlyContinue)
    "tools\llama-* (AI engine)"   = [bool](Get-ChildItem (Join-Path $root "tools") -Recurse -Filter "llama-server.exe" -ErrorAction SilentlyContinue)
    "models\*.gguf (AI model)"    = [bool](Get-ChildItem (Join-Path $root "models") -Filter "*.gguf" -ErrorAction SilentlyContinue)
}
foreach ($k in $have.Keys) { Write-Host ("  {0,-30} {1}" -f $k, $(if ($have[$k]) { "OK" } else { "MISSING" })) }
if ($have.Values -contains $false) {
    Write-Warning ("Some offline components are missing. Run tools\fetch_tools.ps1 -Bundle on an online PC, copy " +
                   "walletchecker-offline-bundle.tar here and run: tar -xf walletchecker-offline-bundle.tar")
}

$qmake = Join-Path $QtDir "bin\qmake.exe"
if (-not (Test-Path $qmake)) { throw "qmake.exe not found in $QtDir\bin" }
$arch = & $qmake -query QT_ARCH 2>$null
if (-not $arch) { $arch = & $qmake -query QMAKE_TARGET.arch 2>$null }
Write-Host "Qt: $(& $qmake -query QT_VERSION)  arch: $arch"
if ($arch -and $arch -notmatch '64') { Write-Warning "This Qt kit is not 64-bit ($arch). The app requires a 64-bit build." }

# ------------------------------------------------------------------ build
$build = Join-Path $root "build-release"
New-Item -ItemType Directory -Force -Path $build | Out-Null
Push-Location $build
& $qmake "$root\WalletChecker.pro" -spec win32-g++ "CONFIG+=release"
if ($LASTEXITCODE -ne 0) { throw "qmake failed" }
& mingw32-make -j $env:NUMBER_OF_PROCESSORS
if ($LASTEXITCODE -ne 0) { throw "build failed" }
Pop-Location

# ------------------------------------------------------------------ assemble
if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$exe = Get-ChildItem -Recurse -Filter WalletChecker.exe $build | Select-Object -First 1
Copy-Item $exe.FullName $OutDir

& (Join-Path $QtDir "bin\windeployqt.exe") --release --compiler-runtime --qmldir "$root\qml" `
    --no-translations (Join-Path $OutDir "WalletChecker.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

# QtQuick.Dialogs falls back to QtQuick.Controls 1 + PrivateWidgets; make sure they are present.
foreach ($mod in @("QtQuick\Controls", "QtQuick\PrivateWidgets", "QtQuick\Dialogs", "QtQuick\Dialogs\Private", "Qt\labs\folderlistmodel", "Qt\labs\settings")) {
    $src = Join-Path $QtDir "qml\$mod"
    if (Test-Path $src) {
        $dst = Join-Path $OutDir "qml\$mod"
        New-Item -ItemType Directory -Force -Path $dst | Out-Null
        Copy-Item -Recurse -Force "$src\*" $dst
    }
}
# Qt.labs / Dialogs need QtWidgets for native file dialogs
foreach ($dll in @("Qt5Widgets.dll")) {
    $p = Join-Path $QtDir "bin\$dll"
    if ((Test-Path $p) -and -not (Test-Path (Join-Path $OutDir $dll))) { Copy-Item $p $OutDir }
}

New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "rules"), (Join-Path $OutDir "models") | Out-Null
Copy-Item "$root\rules\rules.json" (Join-Path $OutDir "rules")
Copy-Item "$root\models\models.json" (Join-Path $OutDir "models")
Get-ChildItem "$root\models" -Filter *.gguf -ErrorAction SilentlyContinue | ForEach-Object {
    Write-Host "  bundling model $($_.Name)"
    Copy-Item $_.FullName (Join-Path $OutDir "models")
}
foreach ($t in @("jre", "jadx", "llama-cuda", "llama-vulkan", "llama-cpu", "llama")) {
    $src = Join-Path $root "tools\$t"
    if (Test-Path $src) {
        Write-Host "  bundling tools\$t"
        Copy-Item -Recurse -Force $src (Join-Path $OutDir "tools\$t")
    }
}
if (-not (Get-ChildItem (Join-Path $OutDir "models") -Filter *.gguf -ErrorAction SilentlyContinue)) {
    Write-Warning "No .gguf model bundled - run tools\fetch_tools.ps1 first, or the app will run in rule-engine-only mode."
}
if (-not (Test-Path (Join-Path $OutDir "tools\jadx"))) {
    Write-Warning "jadx not bundled - APK import will be unavailable. Run tools\fetch_tools.ps1 first."
}

Write-Host "`nDistribution ready: $OutDir"

# ------------------------------------------------------------------ installer
if ($Installer) {
    $iscc = Get-Command iscc.exe -ErrorAction SilentlyContinue
    if (-not $iscc) { $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" } else { $iscc = $iscc.Source }
    if (-not (Test-Path $iscc)) { throw "Inno Setup 6 (ISCC.exe) not found" }
    & $iscc "/DSourceDir=$OutDir" "$root\installer\WalletChecker.iss"
    if ($LASTEXITCODE -ne 0) { throw "installer build failed" }
}
