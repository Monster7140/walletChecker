@echo off
rem Joins model parts downloaded from the GitHub release (e.g. *.gguf.001, *.gguf.002, ...) into
rem the .gguf files WalletChecker loads. Put the parts in this folder (WalletChecker\models) and
rem double-click this file. See join_models.ps1 for details.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0join_models.ps1" %*
pause
