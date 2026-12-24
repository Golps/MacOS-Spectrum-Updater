"""Offline consistency checks for local builds, CI and versioned downloads."""
import plistlib
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
info = plistlib.loads((root / "Info.plist").read_bytes())
version = info["CFBundleShortVersionString"]
build = info["CFBundleVersion"]
assert (version, build) not in {("1.0", "15"), ("1.0.1", "16"), ("1.0.2", "17")}, "Do not reuse the published build identity"
assert f"{version} — build {build}" in (root / f"docs/releases/{version}.md").read_text()
assert f"UPDATER {version} " in (root / "Start-here.txt").read_text()
assert f"build {build}" in (root / "Start-here.txt").read_text()
assert f"Spectrum Updater {version} " in (root / "src/main.c").read_text()
for path in (root / ".github/workflows").glob("*.yml"):
    runners = re.findall(r"runs-on:\s*(\S+)", path.read_text())
    assert runners and "macos-14" not in runners, path
release = (root / ".github/workflows/release.yml").read_text()
assert f"default: v{version}\n" in release
assert f"![Source {version}]" in (root / "README.md").read_text()
assert f"source version {version}, build {build}" in (root / "docs/UPDATE-GUIDE.md").read_text()
assert "Factory V107 first update has simulation coverage only" in (root / "tools/package_github_release.py").read_text()
print(f"Release metadata checked for {version} build {build}.")
