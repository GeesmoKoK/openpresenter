; iscc /DAppVer=0.1.0 /DTree=<installed tree> /DOut=<output dir> openpresenter.iss
[Setup]
AppId={{6B0C5A4E-2D5B-4B57-9C0F-0F5B1B7C6E21}
AppName=OpenPresenter
AppVersion={#AppVer}
AppPublisherURL=https://github.com/GeesmoKoK/openpresenter
DefaultDirName={autopf}\OpenPresenter
DefaultGroupName=OpenPresenter
UninstallFilesDir={app}\bin
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\..\LICENSE
SetupIconFile=openpresenter.ico
UninstallDisplayIcon={app}\bin\openpresenter.exe
Compression=lzma2
SolidCompression=yes
OutputDir={#Out}
OutputBaseFilename=OpenPresenter-{#AppVer}-x64-setup

[Files]
Source: "{#Tree}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion; Excludes: "vc_redist*.exe,\plugins\qmltooling,\plugins\generic"
Source: "..\..\LICENSE"; DestDir: "{app}"
Source: "..\..\THIRD-PARTY.md"; DestDir: "{app}"

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Icons]
Name: "{group}\OpenPresenter"; Filename: "{app}\bin\openpresenter.exe"
Name: "{autodesktop}\OpenPresenter"; Filename: "{app}\bin\openpresenter.exe"; Tasks: desktopicon

[Run]
; no "skipifsilent": the in-app update runs silently and opens the program again
Filename: "{app}\bin\openpresenter.exe"; Description: "{cm:LaunchProgram,OpenPresenter}"; Flags: nowait postinstall
