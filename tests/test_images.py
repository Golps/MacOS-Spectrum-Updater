"""Offline checks only. This script never invokes a USB operation."""
from pathlib import Path
import json
import subprocess
import tempfile
import zipfile
import os
import hashlib
import zlib
def crc_normal(data):
    table = []
    for byte in range(256):
        value = byte << 24
        for _ in range(8):
            value = ((value << 1) ^ (0x04c11db7 if value & 0x80000000 else 0)) & 0xffffffff
        table.append(value)
    value = 0
    for byte in data:
        value = ((value << 8) & 0xffffffff) ^ table[(value >> 24) ^ byte]
    return value
ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'tests/fixtures'
fixtures = ROOT / 'build' / 'fixtures'
fixtures.mkdir(parents=True, exist_ok=True)
cli = ROOT / 'build' / 'spectrum-updater'
reports = []
for name in ('v105', 'v106', 'v108', 'beta03', 'dc9-v101', 'd02-v101', 'd02-beta01'):
    with zipfile.ZipFile(SOURCE / f'{name}.zip') as archive:
        entries = [entry for entry in archive.namelist() if entry.lower().endswith('.bin')]
        assert len(entries) == 1
        data = archive.read(entries[0])
    path = fixtures / f'{name}.bin'
    path.write_bytes(data)
    result = subprocess.run([str(cli), 'inspect', str(path)], text=True, capture_output=True)
    assert result.returncode == 0, result.stderr
    reports.append({'name': name, 'accepted': True, 'output': result.stdout})
    # The safe erase order and the custom-firmware rule rest on these facts.
    loader = hashlib.sha256(data[:0x10000]).hexdigest()
    main_end = int.from_bytes(data[0x1000c:0x10010], 'little')
    print(f"{name}: loader {loader}, first bytes nonzero {any(data[:3])}, "
          f"header {hashlib.sha256(data[0x10000:0x10014] + data[0x10018:0x10080]).hexdigest()}, "
          f"table {hashlib.sha256(data[0x32080:0x33880]).hexdigest()}, "
          f"components {hashlib.sha256(data[main_end:-4]).hexdigest()}")
    # Reject corruptions in boot data, compressed data, table and CRC footer.
    for offset in (0, 0xff00, 0x10000, 0x32080, 0x33880, len(data)-1):
        bad = bytearray(data)
        bad[offset] ^= 1
        with tempfile.NamedTemporaryFile() as f:
            f.write(bad)
            f.flush()
            check = subprocess.run([str(cli), 'inspect', f.name], capture_output=True)
            assert check.returncode != 0, (name, offset)
    # A flash invocation missing hardware identity must reject before opening it.
    check = subprocess.run([str(cli), 'flash', str(path)], capture_output=True)
    assert check.returncode == 2
    # Recalculate outer/app CRCs after corrupting only the staged main CRC.
    # This proves the added integrity layer rejects a superficially repaired file.
    bad = bytearray(data)
    app_start = int.from_bytes(bad[0x10000:0x10004], 'little')
    app_end = int.from_bytes(bad[0x1000c:0x10010], 'little')
    bad[app_end-1] ^= 1
    bad[0x10014:0x10018] = crc_normal(bad[app_start:app_end]).to_bytes(4, 'little')
    bad[-4:] = crc_normal(bad[:-4]).to_bytes(4, 'big')
    with tempfile.NamedTemporaryFile() as f:
        f.write(bad); f.flush()
        check = subprocess.run([str(cli), 'inspect', f.name], text=True, capture_output=True)
        # The loader ignores that CRC16, so on Beta03 this is a custom build.
        # It is never a vendor release, and no other release may differ at all.
        if name == 'beta03':
            assert check.returncode == 0 and 'custom, modified Beta03' in check.stdout
        else:
            assert check.returncode != 0 and 'Staged main-build CRC16' in check.stderr
    raw = data + b'\xa5' * (0x400000-len(data))
    with tempfile.NamedTemporaryFile() as f:
        f.write(raw); f.flush()
        check = subprocess.run([str(cli), 'inspect-backup', f.name], capture_output=True)
        assert check.returncode == 0
        check = subprocess.run([str(cli), 'restore', f.name], capture_output=True)
        assert check.returncode == 2
# A build made the way niklas389's es07fw.py makes one: patch the inflated main
# program and the standby controller, recompress, pad with zeros, fix both CRCs.
def custom_build(data, sections=False):
    out = bytearray(data)
    end = int.from_bytes(out[0x1000c:0x10010], 'little')
    program = bytearray(zlib.decompress(bytes(out[0x33880:end - 6]), -15))
    program[0x1000:0x1010] = bytes(16)
    packer = zlib.compressobj(9, zlib.DEFLATED, -15, 8)
    stream = packer.compress(bytes(program)) + packer.flush()
    room = end - 6 - 0x33880
    assert len(stream) < room
    out[0x33880:end - 6] = stream.ljust(room, b'\0')
    out[0x1a800] ^= 0xff
    if sections:
        out[0x130000] ^= 1
    out[0x10014:0x10018] = crc_normal(out[0x30080:end]).to_bytes(4, 'little')
    out[-4:] = crc_normal(out[:-4]).to_bytes(4, 'big')
    return bytes(out)
beta = (fixtures / 'beta03.bin').read_bytes()
for sections in (False, True):
    path = fixtures / 'custom-beta03.bin'
    path.write_bytes(custom_build(beta, sections))
    check = subprocess.run([str(cli), 'inspect', str(path)], text=True, capture_output=True)
    if sections:
        assert check.returncode != 0 and 'other chips' in check.stderr, check.stderr
    else:
        assert check.returncode == 0 and 'custom, modified Beta03' in check.stdout, check.stderr
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        refused = subprocess.run([str(cli), 'flash', str(path), '--device', '1', '--auto-model', 'ES07D03', '--label-confirm', 'ES07D03',
                                  '--sha256', digest, '--backup', str(ROOT / 'build/never.bin')], text=True, capture_output=True)
        assert refused.returncode == 2 and not (ROOT / 'build/never.bin').exists()
    path.unlink()
(ROOT / 'build' / 'image-tests.json').write_text(json.dumps(reports, indent=2))
print('Offline image tests: 7 vendor releases and raw backups accepted; corruptions and incomplete operations rejected before USB access.')
