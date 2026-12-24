"""Offline arithmetic checks for @ad-walker's ES07D03 report (issue #4).

No device I/O. A zero residue models one comparison only. It makes no claim
about actual DMA semantics, selection, later boot stages or power-loss safety.
"""
import argparse
from array import array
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


def zero_residue_prefixes(start, target):
    """Find every cut where target[:cut] + start[cut:] has CRC zero.

    Work backwards through the initial suffix to get the CRC required at
    each cut. The low byte of the next state determines the table index.
    This is linear in image size. It models ordered byte prefixes only.
    """
    assert len(start) == len(target)
    table = [crc(bytes([x])) for x in range(256)]
    inverse = {c & 255: x for x, c in enumerate(table)}
    assert len(inverse) == 256
    required = array("I", [0]) * (len(start) + 1)
    for pos in range(len(start) - 1, -1, -1):
        state = required[pos + 1]
        index = inverse[state & 255]
        required[pos] = ((index ^ start[pos]) << 24) | ((state ^ table[index]) >> 8)
    state = 0
    if required[0] == 0:
        yield 0
    for pos, byte in enumerate(target, 1):
        state = ((state << 8) & 0xffffffff) ^ table[(state >> 24) ^ byte]
        if state == required[pos]:
            yield pos


def staged_prefixes(image):
    # Phase one can have an incomplete length. Count it separately with
    # the same bounds as residue(). Do not infer DMA behavior from this.
    assert word(image, LENGTH) + 4 == len(image)
    page = image[BLOCK:BLOCK + PAGE]
    slot = bytearray(b"\xff") * WINDOW
    unknown = []
    for count in range(PAGE + 1):
        slot[BLOCK:BLOCK + count] = page[:count]
        result = residue(slot)
        if result is None:
            unknown.append(count)
        else:
            assert result != 0, ("zero residue during first page", count)
    # Phase two already contains the full header page. Passing over that
    # range again in the model is a byte-for-byte no-op, never a real write.
    initial = slot[:len(image)]
    final_change = max(i for i, b in enumerate(image) if initial[i] != b) + 1
    hits = list(zero_residue_prefixes(initial, image))
    assert hits == list(range(final_change, len(image) + 1)), hits[:8]
    print(f"Modeled {len(image) + 1} ordered payload cuts after length-page readback. "
          f"No incomplete payload passed. Unresolved header byte counts: {unknown}")
    return unknown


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
    # Compare the linear scan with complete recomputation at every cut.
    for size in (4, 7, 32, 251, 1024):
        old = bytes((x * 73 + 7) & 255 for x in range(size))
        new = bytes((x * 13 + 9) & 255 for x in range(size - 4))
        new += crc(new).to_bytes(4, "big")
        expected = [i for i in range(size + 1) if crc(new[:i] + old[i:]) == 0]
        assert expected and expected == list(zero_residue_prefixes(old, new))
    dummy = bytearray([0x9a]) * 0x10870
    dummy[LENGTH:LENGTH + 4] = len(dummy).to_bytes(4, "little")
    dummy += crc(dummy).to_bytes(4, "big")
    assert staged_prefixes(dummy) == [33, 34, 35]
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
    assert staged_prefixes(image) == [33, 34, 35]
    print("Pinned Beta03 arithmetic passed. First 64 KiB SHA256:", hashlib.sha256(image[:BLOCK]).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--beta03", action="store_true", help="Require the pinned local Beta03 test fixture")
    args = parser.parse_args()
    synthetic_checks()
    if args.beta03:
        beta03_checks()
