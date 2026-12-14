; 自动生成文件，请勿手改。来源：version.json（W-hid-P23）。
#define MyAppName "HIA-Dir"
#define MyAppVersion "0.1.1"
#define MyAppPublisher "HIA"
#define MyAppExeName "hia-dir.exe"
#define MyAppSetupId "HIA-Dir-0.1.1"

[Setup]
AppId={{B1E7A2C4-6D3F-4A9E-8F21-2C5D9E0A7B13}}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\HIA-Dir
DefaultGroupName={#MyAppName}
OutputBaseFilename=HIA-Dir-0.1.1-windows-x64-setup
SetupIconFile=
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DisableProgramGroupPage=yes
DisableDirPage=auto
UninstallDisplayIcon={app}\{#MyAppExeName}
ChangesAssociations=no
; 升级时保留用户数据目录；卸载时只删程序文件，不删 %APPDATA%\HIA-Dir。
CreateAppDir=yes
VersionInfoVersion=0.1.1
VersionInfoProductName={#MyAppName}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "..\build\hia-dir.exe"; DestDir: "{app}"; Flags: ignoreversion
; 18 套 HugeRTE 主题包随安装版分发（C-hid-P6-S1 B0）。
Source: "..\theme-packs\*"; DestDir: "{app}\theme-packs"; Flags: ignoreversion

[Dirs]
; 用户数据目录独立于安装目录，升级与卸载都不删除。
Name: "{userappdata}\HIA-Dir"; Flags: uninsneveruninstall

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall HIA-Dir"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create desktop shortcut"; GroupDescription: "Additional icons:"

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch HIA-Dir"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; 只删安装目录内的临时数据，用户数据目录（%APPDATA%\HIA-Dir）保留。
Type: filesandordirs; Name: "{app}\data"
