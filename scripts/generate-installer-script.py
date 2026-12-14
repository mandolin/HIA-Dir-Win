# <lang>
# <zh-CN>从 version.json 生成 Inno Setup 脚本，确保安装版版本与单一锚点一致。
# 安装版约定：不接管文件关联、升级保留用户数据、不写多余注册表。
# 设计依据：W-hid-P23、HIA HugeRTE 便携/安装边界约定。</zh-CN>
# <en>Generate the Inno Setup script from the version anchor.</en>
# </lang>
"""Generate the Inno Setup .iss from version.json (single source)."""

import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ANCHOR = REPO / "version.json"
ISS = REPO / "scripts" / "hia-dir.iss"

TEMPLATE = '''; 自动生成文件，请勿手改。来源：version.json（W-hid-P23）。
#define MyAppName "HIA-Dir"
#define MyAppVersion "{version}"
#define MyAppPublisher "HIA"
#define MyAppExeName "hia-dir.exe"
#define MyAppSetupId "HIA-Dir-{version}"

[Setup]
AppId={{{{{guid}}}}}
AppName={{#MyAppName}}
AppVersion={{#MyAppVersion}}
AppPublisher={{#MyAppPublisher}}
DefaultDirName={{autopf}}\\HIA-Dir
DefaultGroupName={{#MyAppName}}
OutputBaseFilename=HIA-Dir-{version}-windows-x64-setup
SetupIconFile=
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DisableProgramGroupPage=yes
DisableDirPage=auto
UninstallDisplayIcon={{app}}\\{{#MyAppExeName}}
ChangesAssociations=no
; 升级时保留用户数据目录；卸载时只删程序文件，不删 %APPDATA%\\HIA-Dir。
CreateAppDir=yes
VersionInfoVersion={version}
VersionInfoProductName={{#MyAppName}}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "..\\build\\{exe}"; DestDir: "{{app}}"; Flags: ignoreversion
; 18 套 HugeRTE 主题包随安装版分发（C-hid-P6-S1 B0）。
Source: "..\\theme-packs\\*"; DestDir: "{{app}}\\theme-packs"; Flags: ignoreversion

[Dirs]
; 用户数据目录独立于安装目录，升级与卸载都不删除。
Name: "{{userappdata}}\\HIA-Dir"; Flags: uninsneveruninstall

[Icons]
Name: "{{group}}\\{{#MyAppName}}"; Filename: "{{app}}\\{{#MyAppExeName}}"
Name: "{{group}}\\Uninstall HIA-Dir"; Filename: "{{uninstallexe}}"
Name: "{{autodesktop}}\\{{#MyAppName}}"; Filename: "{{app}}\\{{#MyAppExeName}}"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create desktop shortcut"; GroupDescription: "Additional icons:"

[Run]
Filename: "{{app}}\\{{#MyAppExeName}}"; Description: "Launch HIA-Dir"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; 只删安装目录内的临时数据，用户数据目录（%APPDATA%\\HIA-Dir）保留。
Type: filesandordirs; Name: "{{app}}\\data"
'''


def main() -> int:
    data = json.loads(ANCHOR.read_text(encoding="utf-8"))
    version = data["version"]
    # 固定 GUID 保证安装程序识别为同一产品的升级，而不是并存安装。
    guid = "B1E7A2C4-6D3F-4A9E-8F21-2C5D9E0A7B13"
    exe = "hia-dir.exe"
    ISS.write_text(TEMPLATE.format(version=version, guid=guid, exe=exe),
                   encoding="utf-8")
    print(f"version={version}")
    print(f"generated={ISS.relative_to(REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
