@echo off
rem WalletChecker one-click download: the app (with JRE, jadx, llama.cpp) and the AI models.
rem Double-click this file. It downloads everything from the latest GitHub release into a
rem "WalletChecker" folder next to this file, checks every file's SHA-256, joins the model parts
rem and creates a desktop shortcut. Run it again to resume an interrupted download.
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$f='%~f0'; $s=[IO.File]::ReadAllText($f); $i=$s.LastIndexOf('#=PS' + '=START'); Invoke-Expression $s.Substring($i)"
echo.
pause
exit /b
#=PS=START
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$base   = 'https://github.com/Monster7140/walletChecker/releases/latest/download'
$root   = (Get-Location).Path
$app    = Join-Path $root 'WalletChecker'
$dl     = Join-Path $root 'WalletChecker-download'
$models = @(
    @{ key = '1'; file = 'Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf'; label = 'Qwen3-Coder 30B (best, 18.6 GB, for 24 GB+ RAM and an 8 GB+ GPU)' },
    @{ key = '2'; file = 'Qwen2.5-Coder-7B-Instruct-Q4_K_M.gguf';    label = 'Qwen2.5-Coder 7B (fallback, 4.7 GB, for weaker PCs)' }
)

function Get-Sha([string]$Path) { (Get-FileHash -Algorithm SHA256 $Path).Hash.ToLower() }

function Get-Verified([string]$Name, [hashtable]$Sums) {
    $out = Join-Path $dl $Name
    $want = $Sums[$Name]
    if ((Test-Path $out) -and $want -and (Get-Sha $out) -eq $want) { Write-Host "  ok (already downloaded)  $Name"; return $out }
    for ($try = 1; $try -le 3; $try++) {
        Write-Host "  downloading  $Name"
        & curl.exe -L --fail --retry 10 --retry-delay 5 --retry-all-errors -C - -# -o $out "$base/$Name"
        if ($LASTEXITCODE -eq 0 -and (-not $want -or (Get-Sha $out) -eq $want)) { return $out }
        Write-Warning "  $Name failed or is damaged (attempt $try of 3), downloading it again"
        Remove-Item -Force -ErrorAction SilentlyContinue $out
    }
    throw "Could not download $Name. Check the internet connection and run this file again."
}

Write-Host ''
Write-Host 'WalletChecker full offline download'
Write-Host '==================================='
Write-Host "Folder: $app"
Write-Host ''
Write-Host 'Which AI model(s)?'
Write-Host '  A = both models (recommended, about 24 GB download)'
foreach ($m in $models) { Write-Host ("  {0} = {1}" -f $m.key, $m.label) }
Write-Host '  N = no model (app only, about 1 GB; the AI review stays off)'
$choice = (Read-Host 'Press Enter for A, or type 1, 2 or N').Trim().ToUpper()
if (-not $choice) { $choice = 'A' }
$wanted = switch ($choice) { 'A' { $models } 'N' { @() } default { @($models | Where-Object { $_.key -eq $choice }) } }
if ($choice -notin @('A', 'N') -and -not $wanted) { throw "Unknown choice '$choice'" }

New-Item -ItemType Directory -Force -Path $dl | Out-Null
$drive = (Get-Item $root).PSDrive
$freeGb = [math]::Round($drive.Free / 1GB, 1)
$needGb = 2 + 2.1 * (($wanted | ForEach-Object { if ($_.key -eq '1') { 18.6 } else { 4.7 } }) | Measure-Object -Sum).Sum
Write-Host ("Free space on {0}: {1} GB, needed while installing: about {2} GB" -f $drive.Name, $freeGb, [math]::Ceiling($needGb))
if ($freeGb -lt $needGb) { Write-Warning 'Not enough free space. Free some space or move this file to another drive, then run it again.'; exit 1 }

Write-Host "`n[1/4] Checksums"
$sumsPath = Join-Path $dl 'SHA256SUMS.txt'
& curl.exe -L --fail --retry 10 -sS -o $sumsPath "$base/SHA256SUMS.txt"
if ($LASTEXITCODE -ne 0) { throw 'Could not download SHA256SUMS.txt from the release.' }
$sums = @{}
foreach ($line in Get-Content $sumsPath) { if ($line -match '^([0-9a-f]{64})\s+\*?(.+)$') { $sums[$Matches[2].Trim()] = $Matches[1] } }

Write-Host "`n[2/4] App (WalletChecker, Qt, JRE, jadx, llama.cpp)"
$zip = Get-Verified 'WalletChecker-win64-full.zip' $sums
Write-Host '  extracting'
Expand-Archive -Force -Path $zip -DestinationPath $root
$modelsDir = Join-Path $app 'models'

Write-Host "`n[3/4] AI models"
if (-not $wanted) { Write-Host '  skipped' }
foreach ($m in $wanted) {
    $target = Join-Path $modelsDir $m.file
    if ((Test-Path $target) -and $sums[$m.file] -and (Get-Sha $target) -eq $sums[$m.file]) { Write-Host "  ok (already installed)  $($m.file)"; continue }
    $parts = @($sums.Keys | Where-Object { $_ -match ('^' + [regex]::Escape($m.file) + '\.\d{3}$') } | Sort-Object)
    if (-not $parts) { throw "The release has no parts for $($m.file) yet. Wait until the release is complete and run this file again." }
    Write-Host "  $($m.label): $($parts.Count) parts"
    foreach ($p in $parts) {
        $placed = Join-Path $modelsDir $p
        if ((Test-Path $placed) -and (Get-Sha $placed) -eq $sums[$p]) { Write-Host "  ok (already downloaded)  $p"; continue }
        $file = Get-Verified $p $sums
        Move-Item -Force $file (Join-Path $modelsDir $p)
    }
}

Write-Host "`n[4/4] Joining the model parts"
Copy-Item -Force $sumsPath (Join-Path $modelsDir 'SHA256SUMS.txt')
if ($wanted) {
    & (Join-Path $modelsDir 'join_models.ps1') -Folder $modelsDir
    if ($LASTEXITCODE) { throw 'Joining the model parts failed. Run this file again to download the damaged parts.' }
}
Remove-Item -Force -ErrorAction SilentlyContinue $zip

$exe = Join-Path $app 'WalletChecker.exe'
try {
    $lnk = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path ([Environment]::GetFolderPath('Desktop')) 'WalletChecker.lnk'))
    $lnk.TargetPath = $exe; $lnk.WorkingDirectory = $app; $lnk.Save()
    Write-Host "`nDesktop shortcut created."
} catch { }
if (-not (Get-ChildItem $dl -ErrorAction SilentlyContinue)) { Remove-Item -Force -Recurse -ErrorAction SilentlyContinue $dl }
Write-Host "`nDone. WalletChecker is in $app and runs without internet."
Write-Host "Start it with the desktop shortcut or $exe"
