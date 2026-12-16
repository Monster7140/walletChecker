<#
.SYNOPSIS
  Downloads everything WalletChecker needs to run fully offline (run ONCE on a PC with internet):
    tools/jre           portable Java 17 runtime (for jadx)
    tools/jadx          jadx APK decompiler
    tools/llama-cuda    llama.cpp server, NVIDIA CUDA build   (+ CUDA runtime DLLs)
    tools/llama-vulkan  llama.cpp server, Vulkan build (AMD / Intel GPUs)
    tools/llama-cpu     llama.cpp server, CPU build (no GPU)
    models/*.gguf       local AI models listed in models/models.json

  After this, copy/package the folder (see deploy_windows.ps1). No network access is needed at runtime.

.PARAMETER Destination
  Folder that contains (or will contain) WalletChecker.exe. Default: repository root.
.PARAMETER Models
  Comma separated model ids from models/models.json, or "all". Default: the 30B-A3B model (best for
  12 GB+ GPUs with 24 GB+ RAM) plus the 7B fallback for weaker PCs.
.PARAMETER Backends
  llama.cpp builds to bundle: any of cuda, vulkan, cpu. Default: all three (the app picks at runtime).
.PARAMETER Bundle
  Also pack tools\ and models\ into one file, walletchecker-offline-bundle.tar, to copy to the offline
  build PC (USB disk). Uses the tar.exe built into Windows 10/11, which handles the multi-GB model files.
  On the offline PC:  tar -xf walletchecker-offline-bundle.tar -C <repository folder>
#>
param(
    [string]$Destination = (Resolve-Path "$PSScriptRoot\..").Path,
    [string]$Models = "qwen3-coder-30b-a3b,qwen2.5-coder-7b",
    [string]$Backends = "cuda,vulkan,cpu",
    [string]$JadxVersion = "1.5.3",
    [int]$JavaMajor = 17,
    [switch]$SkipModels,
    [switch]$Bundle
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$tools = Join-Path $Destination "tools"
$modelsDir = Join-Path $Destination "models"
$tmp = Join-Path $env:TEMP "walletchecker-fetch"
New-Item -ItemType Directory -Force -Path $tools, $modelsDir, $tmp | Out-Null

function Get-File([string]$Url, [string]$OutFile) {
    if (Test-Path $OutFile) { Write-Host "  cached  $OutFile"; return }
    Write-Host "  download $Url"
    $part = "$OutFile.part"
    # curl.exe (built into Windows 10+) resumes and handles multi-GB files well
    $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
    if ($curl) {
        & curl.exe -L --fail --retry 5 --retry-delay 3 -C - -o $part $Url
        if ($LASTEXITCODE -ne 0) { throw "Download failed: $Url" }
    } else {
        Invoke-WebRequest -Uri $Url -OutFile $part -UseBasicParsing
    }
    Move-Item -Force $part $OutFile
}

function Expand-To([string]$Zip, [string]$Dest, [switch]$Flatten) {
    if (Test-Path $Dest) { Remove-Item -Recurse -Force $Dest }
    $x = Join-Path $tmp ([IO.Path]::GetFileNameWithoutExtension($Zip) + "-x")
    if (Test-Path $x) { Remove-Item -Recurse -Force $x }
    Expand-Archive -Path $Zip -DestinationPath $x -Force
    $items = Get-ChildItem $x
    if ($Flatten -and $items.Count -eq 1 -and $items[0].PSIsContainer) { Move-Item $items[0].FullName $Dest }
    else { Move-Item $x $Dest }
}

# ------------------------------------------------------------------ Java runtime
Write-Host "`n[1/4] Java $JavaMajor runtime (Eclipse Temurin JRE, x64)"
$jreZip = Join-Path $tmp "jre$JavaMajor.zip"
Get-File "https://api.adoptium.net/v3/binary/latest/$JavaMajor/ga/windows/x64/jre/hotspot/normal/eclipse?project=jdk" $jreZip
Expand-To $jreZip (Join-Path $tools "jre") -Flatten

# ------------------------------------------------------------------ jadx
Write-Host "`n[2/4] jadx $JadxVersion"
$jadxZip = Join-Path $tmp "jadx-$JadxVersion.zip"
Get-File "https://github.com/skylot/jadx/releases/download/v$JadxVersion/jadx-$JadxVersion.zip" $jadxZip
Expand-To $jadxZip (Join-Path $tools "jadx")

# ------------------------------------------------------------------ llama.cpp
Write-Host "`n[3/4] llama.cpp server ($Backends)"
$ghHeaders = @{ "User-Agent" = "walletchecker-fetch" }
# In GitHub Actions the anonymous API limit (60 calls/hour, shared by the runner's IP) is easy to hit.
if ($env:GITHUB_TOKEN) { $ghHeaders["Authorization"] = "Bearer $env:GITHUB_TOKEN" }
# llama.cpp's "latest" release is not always a binary build (it can be a tooling release with no
# Windows zips), so take the newest release that has a Windows CPU build.
$rel = $null
foreach ($page in 1..3) {
    $list = Invoke-RestMethod -UseBasicParsing -Headers $ghHeaders `
        -Uri "https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=50&page=$page"
    $rel = $list | Where-Object { -not $_.draft -and ($_.assets.name -match 'bin-win-(cpu|avx2)-x64\.zip$') } |
        Select-Object -First 1
    if ($rel -or -not $list) { break }
}
if (-not $rel) { throw "No llama.cpp release with Windows builds found" }
Write-Host "  release $($rel.tag_name)"
$patterns = @{
    "cuda"   = @('bin-win-cuda-12\.\d+-x64\.zip$', '^cudart-llama-bin-win-cuda-12\.\d+-x64\.zip$')
    "vulkan" = @('bin-win-vulkan-x64\.zip$')
    "cpu"    = @('bin-win-cpu-x64\.zip$', 'bin-win-avx2-x64\.zip$')
}
# CUDA: the llama.cpp zip and the CUDA runtime zip (cudart-llama-bin-win-cuda-X.Y-x64.zip, which the
# first pattern also matches) must be the same CUDA version. Prefer CUDA 12 (works with older drivers).
$cudaBin = $rel.assets | Where-Object { $_.name -match '^llama-.*-bin-win-cuda-(\d+\.\d+)-x64\.zip$' } |
    Sort-Object { if ($_.name -match 'cuda-12\.') { 0 } else { 1 } } | Select-Object -First 1
if ($cudaBin -and $cudaBin.name -match 'cuda-(\d+\.\d+)-x64') {
    $v = [regex]::Escape($Matches[1])
    # parentheses matter: in PowerShell the comma binds tighter than +
    $patterns["cuda"] = @(('^' + [regex]::Escape($cudaBin.name) + '$'), "^cudart-llama-bin-win-cuda-$v-x64\.zip$")
    Write-Host "  CUDA build: $($cudaBin.name)"
}
foreach ($b in ($Backends -split ',' | ForEach-Object { $_.Trim().ToLower() } | Where-Object { $_ })) {
    $dest = Join-Path $tools "llama-$b"
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    $found = $false
    foreach ($pat in $patterns[$b]) {
        $asset = $rel.assets | Where-Object { $_.name -match $pat } | Select-Object -First 1
        if (-not $asset) { continue }
        $zip = Join-Path $tmp $asset.name
        Get-File $asset.browser_download_url $zip
        $x = Join-Path $tmp ($asset.name + "-x")
        if (Test-Path $x) { Remove-Item -Recurse -Force $x }
        Expand-Archive -Path $zip -DestinationPath $x -Force
        # copy all files (exe + dll) flat into tools/llama-<backend>
        Get-ChildItem -Recurse -File $x | ForEach-Object { Copy-Item $_.FullName $dest -Force }
        $found = $true
        if ($b -eq "cpu") { break }   # one CPU build is enough
    }
    if (-not $found -or -not (Test-Path (Join-Path $dest "llama-server.exe"))) {
        Write-Warning "  no $b build found in $($rel.tag_name); skipping"
        Remove-Item -Recurse -Force $dest
    } else {
        Write-Host "  installed tools\llama-$b"
    }
}

# ------------------------------------------------------------------ models
Write-Host "`n[4/4] Models"
if ($SkipModels) { Write-Host "  skipped" } else {
    $catalog = Get-Content (Join-Path $Destination "models\models.json") -Raw | ConvertFrom-Json
    $wanted = if ($Models -eq "all") { $catalog.models.id } else { $Models -split ',' | ForEach-Object { $_.Trim() } }
    foreach ($m in $catalog.models) {
        if ($wanted -notcontains $m.id) { continue }
        $out = Join-Path $modelsDir $m.file
        Write-Host "  $($m.name) ($($m.sizeGb) GB)"
        Get-File $m.url $out
    }
}

if ($Bundle) {
    Write-Host "`nPacking offline bundle"
    $tar = Join-Path $Destination "walletchecker-offline-bundle.tar"
    $items = @()
    foreach ($t in @("jre", "jadx", "llama-cuda", "llama-vulkan", "llama-cpu")) {
        if (Test-Path (Join-Path $tools $t)) { $items += "tools/$t" }
    }
    Get-ChildItem $modelsDir -Filter *.gguf -ErrorAction SilentlyContinue | ForEach-Object { $items += "models/$($_.Name)" }
    Push-Location $Destination
    & tar.exe -cf $tar @items
    $rc = $LASTEXITCODE
    Pop-Location
    if ($rc -ne 0) { throw "tar failed" }
    Write-Host "  $tar  ($([math]::Round((Get-Item $tar).Length / 1GB, 1)) GB)"
    Write-Host "  copy it to the offline PC and run there:  tar -xf walletchecker-offline-bundle.tar -C <repository folder>"
}

Write-Host "`nDone. WalletChecker can now run completely offline from $Destination"
