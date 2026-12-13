# <lang>
# <zh-CN>独立环境冒烟：把发布候选产物放到与开发目录无关的临时路径，
# 验证便携版解压启动、安装版静默安装/卸载与用户数据保留。
# 结果不写入代码仓；只输出真实观察（不臆造"跨机器"结论）。
# 设计依据：C-hid-P4 退出条件 §3、W-hid-P24。</zh-CN>
# <en>Isolated-environment smoke test for release candidates.</en>
# </lang>
"""Smoke-test release candidates from an isolated directory."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
OUTPUT = REPO / "output"
ANCHOR = REPO / "version.json"


def portable_smoke(root: Path, version: str) -> dict:
    zip_path = OUTPUT / f"HIA-Dir-{version}-windows-x64-portable.zip"
    dest = root / "portable"
    dest.mkdir()
    try:
        shutil.unpack_archive(str(zip_path), str(dest))
    except Exception as exc:
        return {"case": "portable", "pass": False, "error": str(exc)}
    exe = dest / "hia-dir.exe"
    files = sorted(p.name for p in dest.iterdir() if p.is_file())
    if not exe.exists():
        return {"case": "portable", "pass": False, "error": "exe missing"}
    proc = subprocess.Popen([str(exe)], cwd=str(dest))
    try:
        time.sleep(2)
        alive = proc.poll() is None
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
    return {
        "case": "portable",
        "pass": alive and "README.md" in files,
        "launched_and_stayed_alive": alive,
        "files": files,
    }


def installer_smoke(root: Path, version: str) -> dict:
    setup = OUTPUT / f"HIA-Dir-{version}-windows-x64-setup.exe"
    target = root / "installed"
    log = root / "install.log"
    args = [str(setup), "/VERYSILENT", "/NORESTART", "/SUPPRESSMSGBOXES",
            f"/DIR={target}", f"/LOG={log}"]
    try:
        result = subprocess.run(args, capture_output=True, text=True, timeout=180)
    except Exception as exc:
        return {"case": "installer", "pass": False, "error": str(exc)}
    exe_ok = (target / "hia-dir.exe").exists()
    user_data = Path(os.environ.get("APPDATA", "")) / "HIA-Dir"
    data_ok = user_data.exists()

    uninstaller = next(target.glob("unins*.exe"), None)
    uninstall_ok = False
    ulog = root / "uninstall.log"
    if uninstaller:
        ulog = root / "uninstall.log"
        ures = subprocess.run([str(uninstaller), "/VERYSILENT", "/NORESTART",
                               "/SUPPRESSMSGBOXES", f"/LOG={ulog}"],
                              capture_output=True, text=True, timeout=180)
        uninstall_ok = ures.returncode == 0 and not (target / "hia-dir.exe").exists()
        # 卸载程序退出后日志文件句柄可能短暂未释放，等一下再删，
        # 否则 TemporaryDirectory 清理会因占用而失败。
        if ulog.exists():
            for _ in range(20):
                try:
                    ulog.unlink()
                    break
                except PermissionError:
                    time.sleep(0.25)
    return {
        "case": "installer",
        "pass": result.returncode == 0 and exe_ok and data_ok and uninstall_ok,
        "install_exit": result.returncode,
        "exe_installed": exe_ok,
        "user_data_dir_created": data_ok,
        "uninstall_clean": uninstall_ok,
    }


def main() -> int:
    version = json.loads(ANCHOR.read_text(encoding="utf-8"))["version"]
    results = []
    with tempfile.TemporaryDirectory(prefix="hid-release-smoke-") as td:
        root = Path(td)
        results.append(portable_smoke(root, version))
        results.append(installer_smoke(root, version))
    for r in results:
        print(json.dumps(r, ensure_ascii=False))
    ok = all(r.get("pass", False) for r in results)
    print(f"smoke={'PASS' if ok else 'FAIL'} cases={len(results)}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
