"""Offline consistency checks for local builds, CI and versioned downloads."""
import plistlib
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
info = plistlib.loads((root / "Info.plist").read_bytes())
version = info["CFBundleShortVersionString"]
build = info["CFBundleVersion"]
assert (version, build) != ("1.0", "15"), "Do not reuse the published build identity"
assert f"{version} — build {build}" in (root / f"docs/releases/{version}.md").read_text()
assert f"UPDATER {version} " in (root / "Start-here.txt").read_text()
assert f"build {build}" in (root / "Start-here.txt").read_text()
assert f"Spectrum Updater {version} " in (root / "src/main.c").read_text()
for path in (root / ".github/workflows").glob("*.yml"):
    runners = re.findall(r"runs-on:\s*(\S+)", path.read_text())
    assert runners and "macos-14" not in runners, path
release = (root / ".github/workflows/release.yml").read_text()
assert f"default: v{version}\n" in release
print(f"Release metadata checked for {version} build {build}.")
