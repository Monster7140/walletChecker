; Inno Setup 6 script - built by tools\deploy_windows.ps1 -Installer
; Models are many GB, so the installer is split into several .bin files (DiskSpanning).
#ifndef SourceDir
  #define SourceDir "..\dist\WalletChecker"
#endif

[Setup]
AppName=WalletChecker
AppVersion=1.0.0
AppPublisher=WalletChecker
DefaultDirName={autopf}\WalletChecker
DefaultGroupName=WalletChecker
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\dist
OutputBaseFilename=WalletChecker-Setup
Compression=lzma2/fast
SolidCompression=no
DiskSpanning=yes
DiskSliceSize=max
SetupIconFile=..\resources\icons\app.ico
UninstallDisplayIcon={app}\WalletChecker.exe
WizardStyle=modern

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\WalletChecker"; Filename: "{app}\WalletChecker.exe"
Name: "{autodesktop}\WalletChecker"; Filename: "{app}\WalletChecker.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Registry]
; "Open with WalletChecker" for APK files
Root: HKA; Subkey: "Software\Classes\.apk\OpenWithProgids"; ValueType: string; ValueName: "WalletChecker.apk"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\WalletChecker.apk\shell\open\command"; ValueType: string; ValueData: """{app}\WalletChecker.exe"" ""%1"""; Flags: uninsdeletekey

[Run]
Filename: "{app}\WalletChecker.exe"; Description: "Launch WalletChecker"; Flags: nowait postinstall skipifsilent
