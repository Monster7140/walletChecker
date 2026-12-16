<#
.SYNOPSIS
  Joins split model files from the WalletChecker GitHub release back into single .gguf files.

  GitHub release files are limited to 2 GiB each, so the large models are published as parts:
     Qwen3-Coder-30B-A3B-Instruct-Q4_K_M.gguf.001, .002, ...
  Download every part of a model into the folder that holds this script (WalletChecker\models),
  then run join-models.cmd (or this script). For each model it:
     1. checks that no part is missing,
     2. joins the parts in order into <model>.gguf,
     3. verifies the SHA-256 against SHA256SUMS.txt when that file is next to the parts,
     4. deletes the parts (use -KeepParts to keep them).
  Joining needs free disk space for the parts plus the joined file (about 2x the model size).
.PARAMETER Folder
  Folder with the parts. Default: the folder of this script.
#>
param(
    [string]$Folder = $PSScriptRoot,
    [switch]$KeepParts
)

$ErrorActionPreference = "Stop"
$sums = @{}
$sumFile = Join-Path $Folder "SHA256SUMS.txt"
if (Test-Path $sumFile) {
    foreach ($line in Get-Content $sumFile) {
        if ($line -match '^([0-9a-fA-F]{64})\s+\*?(.+)$') { $sums[$Matches[2].Trim()] = $Matches[1].ToLower() }
    }
}

$firsts = Get-ChildItem $Folder -Filter "*.gguf.001"
if (-not $firsts) { Write-Host "No *.gguf.001 files found in $Folder"; exit 0 }

$failed = $false
foreach ($first in $firsts) {
    $name = $first.Name.Substring(0, $first.Name.Length - 4)          # strip ".001"
    $target = Join-Path $Folder $name
    $parts = @(Get-ChildItem $Folder -Filter "$name.*" | Where-Object { $_.Name -match '\.\d{3}$' } | Sort-Object Name)
    $count = $parts.Count
    $last = [int]($parts[-1].Name.Substring($parts[-1].Name.Length - 3))
    $expected = $null
    $listed = @($sums.Keys | Where-Object { $_ -match ('^' + [regex]::Escape($name) + '\.\d{3}$') }).Count
    if ($listed) { $expected = $listed }
    if ($last -ne $count -or ($expected -and $count -ne $expected)) {
        $want = if ($expected) { $expected } else { $last }
        Write-Warning "$name : found $count part(s), expected $want. Download the missing parts and run again."
        $failed = $true; continue
    }

    Write-Host "Joining $count parts into $name ..."
    $out = [IO.File]::Create("$target.joining")
    try {
        foreach ($p in $parts) {
            Write-Host "  $($p.Name)"
            $in = [IO.File]::OpenRead($p.FullName)
            try { $in.CopyTo($out, 16MB) } finally { $in.Dispose() }
        }
    } finally { $out.Dispose() }

    if ($sums.ContainsKey($name)) {
        Write-Host "  checking SHA-256 (takes a minute for large models) ..."
        $hash = (Get-FileHash -Algorithm SHA256 "$target.joining").Hash.ToLower()
        if ($hash -ne $sums[$name]) {
            Remove-Item "$target.joining"
            Write-Warning "$name : checksum mismatch. One of the parts is damaged; download it again."
            $failed = $true; continue
        }
        Write-Host "  checksum OK"
    } else {
        Write-Host "  (SHA256SUMS.txt not found next to the parts, checksum not verified)"
    }
    Move-Item -Force "$target.joining" $target
    if (-not $KeepParts) { $parts | Remove-Item }
    Write-Host "Done: $target"
}
if ($failed) { exit 1 }
