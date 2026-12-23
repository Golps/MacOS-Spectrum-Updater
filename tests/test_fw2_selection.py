"""Offline arithmetic checks for @ad-walker's ES07D03 report (issue #4).

No device I/O. A zero residue models one comparison only. It makes no claim
about actual DMA semantics, selection, later boot stages or power-loss safety.
"""
import argparse
import hashlib
import json
from pathlib import Path
import zlib

ROOT = Path(__file__).resolve().parents[1]
WINDOW = 0x400000
BLOCK = 0x10000
PAGE = 256
LENGTH = BLOCK + 0x20
REVERSE = bytes(int(f"{x:08b}"[::-1], 2) for x in range(256))


def crc(data):
    """Use zlib independently of the updater's MSB-first bit loop."""
    # Reverse per-byte bit order, undo zlib's initial/final XORs, reverse result.
    reflected = zlib.crc32(data.translate(REVERSE), 0xFFFFFFFF) ^ 0xFFFFFFFF
    return int.from_bytes(reflected.to_bytes(4, "little").translate(REVERSE), "big")


def word(data, offset):
    return int.from_bytes(data[offset:offset + 4], "little")


def residue(fw2):
    assert len(fw2) == WINDOW
    length = (word(fw2, LENGTH) + 4) & 0xFFFFFFFF
    # Unknown hardware behavior. Do not treat an empty slice as a passed CRC,
    # clip a request to the window, or assume a timeout leads to FW1.
    if not 0 < length <= WINDOW:
        return None
    return crc(fw2[:length])


def synthetic_checks():
    assert crc(b"123456789") == 0x89A1897F
    fw2 = bytearray(b"\xff") * WINDOW
    assert residue(fw2) == 0x48647D00
    fw2[:3] = bytes(3)
    assert residue(fw2) == 0
    fw2[:BLOCK] = bytes(BLOCK)
    assert residue(fw2) == 0
    fw2[2] = 0xff
    assert residue(fw2) != 0
    fw2[:BLOCK] = bytes(BLOCK)
    fw2[LENGTH:LENGTH + 4] = bytes(4)
    assert residue(fw2) == 0  # length 0 + 4 covers only four zero bytes
    # A torn length page could include only a subset of intended 1-to-0
    # transitions. No probability or particular flash behavior is assumed.
    fw2[:BLOCK] = b"\xff" * BLOCK
    for torn in (0xFFFFFFFC, 0xFFFFFF70, 0xFFFF8470, 0xFF148470):
        assert torn & 0x148470 == 0x148470
        fw2[LENGTH:LENGTH + 4] = torn.to_bytes(4, "little")
        assert residue(fw2) is None
    print("Synthetic FW2 arithmetic passed. Zero and oversized requests remain unresolved.")


def beta03_checks():
    catalog = json.loads((ROOT / "config/firmware-catalog.json").read_text())["firmware"]
    pin = next(row for row in catalog if row["id"] == "beta03")
    path = ROOT / "tests/fixtures/beta03.bin"
    if path.stat().st_size != pin["byteCount"]:
        raise ValueError("Unexpected Beta03 fixture size")
    image = path.read_bytes()
    if hashlib.sha256(image).hexdigest() != pin["sha256"]:
        raise ValueError("Unexpected Beta03 fixture hash")
    assert word(image, LENGTH) == len(image) - 4 == 0x148470
    start, end = word(image, BLOCK), word(image, BLOCK + 12)
    assert (start, end) == (0x30080, 0x124D11)
    assert crc(image[start:end]) == word(image, BLOCK + 20) == 0x94CD4117
    fw2 = bytearray(b"\xff") * WINDOW
    fw2[:len(image)] = image
    assert residue(fw2) == 0
    fw2[:len(image)] = b"\xff" * len(image)
    fw2[:BLOCK] = bytes(BLOCK)
    fw2[BLOCK:BLOCK + PAGE] = image[BLOCK:BLOCK + PAGE]
    assert residue(fw2) != 0
    print("Pinned Beta03 arithmetic passed. First 64 KiB SHA256:", hashlib.sha256(image[:BLOCK]).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--beta03", action="store_true", help="Require the pinned local Beta03 test fixture")
    args = parser.parse_args()
    synthetic_checks()
    if args.beta03:
        beta03_checks()
