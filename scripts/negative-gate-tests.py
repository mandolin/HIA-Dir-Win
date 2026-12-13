# <lang>
# <zh-CN>门禁负向证明：注入已知错误样本，验证门禁确实会失败。
# 避免"结构达标≠语义充分"：门禁不是摆设，坏样本必须被抓住。
# 不修改真实源码，全部在临时目录进行。
# 设计依据：C-hid-P4 共同目标 §3。</zh-CN>
# <en>Negative gate proofs: inject known-bad samples and assert gates fail.</en>
# </lang>
"""Negative gate proofs for HIA-Dir layered gates."""

import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SCRIPT = REPO / "scripts" / "check-comment-profile.ps1"
ACCESS = REPO / "scripts" / "check-accessibility.py"


def run(cmd: list, cwd: Path) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, cwd=str(cwd), capture_output=True,
                          text=True, timeout=120)


def proof_comment_profile(tmp: Path) -> bool:
    """Inject a source file missing bilingual tags; gate must fail."""
    root = tmp / "bad-comment"
    (root / "src").mkdir(parents=True)
    bad = root / "src" / "bad.cpp"
    bad.write_text("int main() { return 0; }\n", encoding="utf-8")
    result = run(["pwsh", "-NoProfile", "-File", str(SCRIPT), "-Root", str(root)],
                 tmp)
    passed = result.returncode != 0
    print(f"{'PASS' if passed else 'FAIL'} negative/comment-profile: "
          f"gate exit={result.returncode}")
    if not passed:
        print(result.stdout[-500:])
    return passed


def proof_accessibility_theme(tmp: Path) -> bool:
    """Inject a theme pack with a semantic field; gate must fail."""
    root = tmp / "bad-theme"
    shutil.copytree(REPO, root, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("build", ".git"))
    pack = root / "theme-packs" / "huge-bad-negative.json"
    pack.write_text(
        '{"id":"bad","dark":false,"semantic":{"x":"y"},"primitive":{}}\n',
        encoding="utf-8")
    result = run([sys.executable, str(root / "scripts" / "check-accessibility.py")],
                 root)
    passed = result.returncode != 0
    print(f"{'PASS' if passed else 'FAIL'} negative/accessibility-semantic: "
          f"gate exit={result.returncode}")
    if not passed:
        print(result.stdout[-500:])
    return passed


def proof_accessibility_shortcut(tmp: Path) -> bool:
    """Remove a documented shortcut binding; gate must fail."""
    root = tmp / "bad-shortcut"
    shutil.copytree(REPO, root, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("build", ".git"))
    main_cpp = root / "src" / "main.cpp"
    text = main_cpp.read_text(encoding="utf-8")
    # 移除一个绑定标记，但保留文档承诺 → gate 应发现文档与代码不一致。
    if "'D'" not in text:
        print("FAIL negative/shortcut: fixture setup could not find 'D' binding")
        return False
    main_cpp.write_text(text.replace("'D'", "'X'", 1), encoding="utf-8")
    result = run([sys.executable, str(root / "scripts" / "check-accessibility.py")],
                 root)
    passed = result.returncode != 0
    print(f"{'PASS' if passed else 'FAIL'} negative/shortcut-binding: "
          f"gate exit={result.returncode}")
    if not passed:
        print(result.stdout[-500:])
    return passed


def proof_empty_site(tmp: Path) -> bool:
    """Empty site/dist must fail the link checker (no false positive)."""
    root = tmp / "bad-site"
    shutil.copytree(REPO, root, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("build", ".git"))
    dist = root / "site" / "dist"
    if dist.exists():
        shutil.rmtree(dist)
    dist.mkdir(parents=True)
    result = run([sys.executable, str(root / "scripts" / "check-site-links.py")],
                 root)
    passed = result.returncode != 0
    print(f"{'PASS' if passed else 'FAIL'} negative/empty-site: "
          f"gate exit={result.returncode}")
    if not passed:
        print(result.stdout[-500:])
    return passed


def proof_version_drift(tmp: Path) -> bool:
    """Change the anchor version but leave CHANGELOG stale; gate must fail."""
    root = tmp / "bad-version"
    shutil.copytree(REPO, root, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("build", ".git"))
    anchor = root / "version.json"
    data = json.loads(anchor.read_text(encoding="utf-8"))
    data["version"] = "9.9.9"
    anchor.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n",
                      encoding="utf-8")
    result = run([sys.executable, str(root / "scripts" / "check-version.py")],
                 root)
    passed = result.returncode != 0
    print(f"{'PASS' if passed else 'FAIL'} negative/version-drift: "
          f"gate exit={result.returncode}")
    if not passed:
        print(result.stdout[-500:])
    return passed


def proof_command_conflict(tmp: Path) -> bool:
    """Duplicate shortcut in command registry must fail the gate."""
    root = tmp / "bad-commands"
    shutil.copytree(REPO, root, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("build", ".git"))
    registry = root / "commands.json"
    data = json.loads(registry.read_text(encoding="utf-8"))
    data["commands"][1]["key"] = data["commands"][0]["key"]
    registry.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n",
                        encoding="utf-8")
    result = run([sys.executable, str(root / "scripts" / "check-commands.py")],
                 root)
    passed = result.returncode != 0
    print(f"{'PASS' if passed else 'FAIL'} negative/command-conflict: "
          f"gate exit={result.returncode}")
    if not passed:
        print(result.stdout[-500:])
    return passed


def main() -> int:
    results = []
    with tempfile.TemporaryDirectory(prefix="hid-gate-negative-") as td:
        tmp = Path(td)
        results.append(proof_command_conflict(tmp))
        results.append(proof_comment_profile(tmp))
        results.append(proof_accessibility_theme(tmp))
        results.append(proof_accessibility_shortcut(tmp))
        results.append(proof_empty_site(tmp))
        results.append(proof_version_drift(tmp))

    passed = sum(results)
    print(f"negative_proofs={passed}/{len(results)}")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
