"""Create a GitHub app asset without firmware, private data, or build caches."""
from pathlib import Path
import os
import argparse, hashlib, json, plistlib, shutil, subprocess, tempfile, zipfile

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--version', required=True, help='App marketing version; must match Info.plist')
parser.add_argument('--app', type=Path, default=ROOT / 'build/Spectrum Updater.app')
parser.add_argument('--output', type=Path, default=ROOT / 'build/release')
args = parser.parse_args()
app = args.app.resolve()
info = plistlib.loads((app / 'Contents/Info.plist').read_bytes())
if info['CFBundleShortVersionString'] != args.version:
    raise ValueError('Requested package version differs from the app')
subprocess.run(['codesign', '--verify', '--deep', '--strict', str(app)], check=True)
for name in ['SpectrumUpdater', 'spectrum-updater']:
    archs = subprocess.check_output(['lipo', '-archs', str(app / 'Contents/MacOS' / name)], text=True).split()
    if set(archs) != {'arm64', 'x86_64'}:
        raise ValueError('Both Apple Silicon and Intel executables are required')
if (app / 'Contents/Resources/Firmware').exists():
    raise ValueError('Public app must not bundle firmware')
args.output.mkdir(parents=True, exist_ok=True)
archive = args.output / ('Spectrum-Updater-' + args.version + '-macOS.zip')
if archive.exists():
    raise ValueError('Package already exists; use an empty output directory')
with tempfile.TemporaryDirectory(prefix='spectrum-release-') as temp:
    package = Path(temp) / 'Spectrum Updater'
    package.mkdir()
    shutil.copytree(app, package / 'Spectrum Updater.app')
    # Published packages always use the immutable source revision from CI.
    # An exported local source tree may lack a .git directory.
    revision = os.environ.get('GITHUB_SHA') or 'main'
    if os.environ.get('GITHUB_ACTIONS') == 'true' and revision == 'main':
        raise ValueError('Missing CI source revision')
    if revision != 'main' and (len(revision) != 40 or any(c not in '0123456789abcdef' for c in revision)):
        raise ValueError('Invalid source commit')
    guide = f'https://github.com/Golps/MacOS-Spectrum-Updater/blob/{revision}/docs/'
    start = (ROOT / 'Start-here.txt').read_text().replace('/blob/main/docs/', f'/blob/{revision}/docs/')
    (package / 'Start Here.txt').write_text(start)
    shutil.copy2(ROOT / 'LICENSE', package / 'LICENSE.txt')
    (package / 'Compatibility.txt').write_text(
        'Spectrum Updater ' + args.version + ' — build ' + info['CFBundleVersion'] + '\n\n'
        'macOS 13+, Apple Silicon and Intel. Ad-hoc signed, not Apple-notarized.\n'
        'Profiles: ES07D03, ES07DC9, ES07E30, ES07D02. Exact stock catalog, or a modified V108 Beta 3.\n'
        'A normal ES07D03 scaler update was reported on one physical unit with an earlier build.\n'
        'The separate Factory V107 first update has simulation coverage only.\n'
        'Its private snapshot cannot be restored. Loss of power or USB during a write can prevent startup.\n'
        'Hub/PD and other model units: offline tests; physical validation outstanding.\n'
        'Repair, replacing unlisted firmware, custom firmware and recovery after an interruption: simulation coverage only.\n'
        'Excluded: D01, DCA, OLED, other modified images, unknown installed releases.\n'
        'No vendor firmware is included. USB raw whole-chip automatic restore is not offered.\n\n'
        f'Guide: {guide}UPDATE-GUIDE.md\n'
        'Support: https://github.com/Golps/MacOS-Spectrum-Updater/issues\n')
    checked = 0
    for file in package.rglob('*'):
        if not file.is_file():
            continue
        data = file.read_bytes()
        if b'/Users/' in data or b'/private/var/folders/' in data:
            raise ValueError('Private workstation path detected in package')
        if file.suffix.lower() in {'.bin', '.exe', '.zip'}:
            raise ValueError('Unexpected firmware/installer/archive included')
        checked += 1
    subprocess.run(['xattr', '-cr', str(package)], check=True)
    subprocess.run(['ditto', '-c', '-k', '--keepParent', '--norsrc', '--noextattr', str(package), str(archive.resolve())], check=True)
    with zipfile.ZipFile(archive) as z:
        for name in ('Start Here.txt', 'Compatibility.txt'):
            if (guide + 'UPDATE-GUIDE.md') not in z.read('Spectrum Updater/' + name).decode():
                raise ValueError('Packaged guide must point to the build revision')
        if z.testzip() is not None:
            raise ValueError('Archive integrity check failed')
        if any('/Firmware/' in n or '__MACOSX/' in n for n in z.namelist()):
            raise ValueError('Unexpected firmware or metadata inside archive')
digest = hashlib.sha256(archive.read_bytes()).hexdigest()
(args.output / 'SHA256SUMS.txt').write_text(digest + '  ' + archive.name + '\n')
report = {
    'source_revision': revision,
    'version': args.version, 'build': info['CFBundleVersion'], 'archive': archive.name,
    'bytes': archive.stat().st_size, 'sha256': digest, 'architectures': ['arm64', 'x86_64'],
    'signature': 'ad-hoc verified', 'apple_notarized': False, 'firmware_bundled': False,
    'files_privacy_scanned': checked, 'hardware_operations_performed': False,
    'hub_PD_hardware_validated': False,
}
(args.output / 'package-report.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report))
