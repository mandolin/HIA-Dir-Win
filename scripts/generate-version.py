# <lang>
# <zh-CN>版本单一来源：从 version.json 生成 C++ 头文件与文档片段。
# 所有版本信息只从锚点派生，禁止手工修改生成物。
# 规则参考 HIA HugeRTE docs/versioning.md，改为单一来源 + 生成。
# 设计依据：C-hid-P4 共同目标 §4、W-hid-P22。</zh-CN>
# <en>Generate version header and doc snippet from the single source version.json.</en>
# </lang>
"""Generate version artifacts from the single source of truth."""

import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ANCHOR = REPO / "version.json"
HEADER = REPO / "src" / "generated" / "version.h"
DOC_SNIPPET = REPO / "docs" / "version.md"
VERSION_RC = REPO / "src" / "generated" / "version.rc"

VERSION_RE = re.compile(r"^\d+\.\d+\.\d+(?:-fix\.\d+)?$")


def load_anchor() -> dict:
    if not ANCHOR.exists():
        raise SystemExit(f"missing version anchor: {ANCHOR}")
    data = json.loads(ANCHOR.read_text(encoding="utf-8"))
    version = data.get("version", "")
    if not VERSION_RE.match(version):
        raise SystemExit(f"invalid version format: {version!r}")
    return data


def generate(data: dict) -> None:
    version = data["version"]
    stage = data.get("stage", "alpha")
    date = data.get("date", "")
    if not re.match(r"^\d{4}-\d{2}-\d{2}$", date):
        raise SystemExit(f"invalid or missing date in anchor: {date!r}")
    major, minor, patch = re.match(r"^(\d+)\.(\d+)\.(\d+)", version).groups()

    HEADER.parent.mkdir(parents=True, exist_ok=True)
    HEADER.write_text(
        "// <lang>\n"
        "// <zh-CN>自动生成文件，请勿手改。来源：version.json（W-hid-P22）。</zh-CN>\n"
        "// <en>Generated from version.json. Do not edit.</en>\n"
        "// </lang>\n"
        "#pragma once\n\n"
        f'#define HID_VERSION_STRING L"{version}"\n'
        f"#define HID_VERSION_MAJOR {major}\n"
        f"#define HID_VERSION_MINOR {minor}\n"
        f"#define HID_VERSION_PATCH {patch}\n"
        f'#define HID_VERSION_STAGE L"{stage}"\n'
        f'#define HID_VERSION_DATE L"{date}"\n',
        encoding="utf-8",
    )

    DOC_SNIPPET.write_text(
        "# 版本\n\n"
        f"当前版本：`{version}`（{stage}）\n\n"
        "版本锚点是 `version.json`；`src/generated/version.h`、"
        "`src/generated/version.rc` 与本文均由 "
        "`scripts/generate-version.py` 生成，**不要手工修改生成物**。\n\n"
        "数据结构版本 `kLayoutVersion` 与应用版本独立，见 "
        "`src/core/layout_tree.h`；两者不得混用。\n",
        encoding="utf-8",
    )

    # Windows 版本资源：安装程序升级判断与资源管理器属性页依赖此元数据。
    VERSION_RC.write_text(
        "// <lang>\n"
        "// <zh-CN>自动生成文件，请勿手改。来源：version.json（W-hid-P23）。</zh-CN>\n"
        "// <en>Generated from version.json. Do not edit.</en>\n"
        "// </lang>\n"
        "#include <windows.h>\n\n"
        "VS_VERSION_INFO VERSIONINFO\n"
        f"FILEVERSION     {major},{minor},{patch},0\n"
        f"PRODUCTVERSION  {major},{minor},{patch},0\n"
        "FILEFLAGSMASK   VS_FFI_FILEFLAGSMASK\n"
        "FILEFLAGS       0\n"
        "FILEOS          VOS_NT_WINDOWS32\n"
        "FILETYPE        VFT_APP\n"
        "FILESUBTYPE     VFT2_UNKNOWN\n"
        "BEGIN\n"
        '    BLOCK "StringFileInfo"\n'
        "    BEGIN\n"
        '        BLOCK "040904b0"\n'
        "        BEGIN\n"
        '            VALUE "CompanyName",      "HIA"\n'
        '            VALUE "FileDescription",  "HIA-Dir"\n'
        f'            VALUE "FileVersion",      "{version}"\n'
        '            VALUE "InternalName",     "hia-dir"\n'
        '            VALUE "OriginalFilename", "hia-dir.exe"\n'
        '            VALUE "ProductName",      "HIA-Dir"\n'
        f'            VALUE "ProductVersion",   "{version}"\n'
        "        END\n"
        "    END\n"
        '    BLOCK "VarFileInfo"\n'
        "    BEGIN\n"
        "        VALUE \"Translation\", 0x409, 1200\n"
        "    END\n"
        "END\n",
        encoding="utf-8",
    )

    print(f"version={version} stage={stage}")
    print(f"generated={HEADER.relative_to(REPO)}")
    print(f"generated={VERSION_RC.relative_to(REPO)}")
    print(f"generated={DOC_SNIPPET.relative_to(REPO)}")


def main() -> int:
    generate(load_anchor())
    return 0


if __name__ == "__main__":
    sys.exit(main())
