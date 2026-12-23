"""Inspect the pinned Beta03 loader without emitting firmware or disassembly.

Relevant AEON R2 instruction formats are described in eb4x/ghidra-plugin-aeon
(5299eebd) and niklas389/dough_es07d03_firmware/tools/aeon (75b2a20b).
This small independent reader reports only arithmetic and control-flow evidence
within the functions identified by the upstream firmware map. A match in a
vendor file cannot prove which loader is running on an individual monitor.
"""
from hashlib import sha256
from test_fw2_selection import ROOT

BETA03 = "d9be1e1c7aad81813faa7490a200fe6cfb83d0f371169f4ff94b829ea64c5ce3"


def signed(value, bits):
    sign = 1 << (bits - 1)
    return (value ^ sign) - sign


def instructions(data, start, end, relocation=0):
    """Yield only instructions that bear on the hypotheses below."""
    pc = start
    while pc < end:
        tag = data[pc] >> 5
        width = 3 if tag < 4 else 2 if tag == 4 else 4
        word = int.from_bytes(data[pc:pc + width], "big")
        address = pc + relocation
        pc += width
        op = word >> (width * 8 - 6)
        dest = (word >> (width * 8 - 11)) & 31
        src = (word >> (width * 8 - 16)) & 31
        if op in (10, 11):
            yield address, "call" if op == 10 else "jump", address + signed(word & 0x3ffff, 18)
        elif op == 36:
            yield address, "jump", address + signed(word & 1023, 10)
        elif op == 57:
            yield address, "jump" if word & 1 else "call", address + signed((word >> 1) & 0x1ffffff, 25)
        elif op == 8 and word & 1:
            yield address, "if-flag" if word & 2 == 0 else "unless-flag", address + signed((word >> 2) & 65535, 16)
        elif op == 8 and (word >> 10) & 7 == 0:
            yield address, f"r{dest}{'!=' if word & 2 else '=='}0", address + signed((word >> 2) & 255, 8)
        elif op in (1, 37):
            value = word & (8191 if op == 1 else 31)
            if value in (1, 0x40, 0x41, 0x100):
                yield address, f"r{dest} high word", value
        elif op in (3, 59) and word & 3 == 2:
            delta = signed(word & (252 if op == 3 else 65532), 8 if op == 3 else 16)
            if delta in (0, 12, 20, 32):
                yield address, f"r{dest} word from r{src} offset", delta
        elif op in (7, 39, 63):
            bits = {7: 8, 39: 5, 63: 16}[op]
            delta = signed(word & ((1 << bits) - 1), bits)
            if delta in (4, 32, 0x724d, 0x4eb8):
                yield address, f"r{dest} adds to r{dest if op == 39 else src}", delta
        elif op in (20, 50):
            value = word & (255 if op == 20 else 65535)
            if value in (4, 32, 0x724d, 0x4eb8):
                yield address, f"r{dest} OR r{src}", value


def main():
    image = (ROOT / "tests/fixtures/beta03.bin").read_bytes()
    if len(image) != 0x148474 or sha256(image).hexdigest() != BETA03:
        raise SystemExit("Expected the pinned stock Beta03 file")
    # Function addresses from docs/firmware-map.md at 75b2a20b. Stage two is
    # linked for 0x1000100 while stored at 0x724D in the package.
    stage1 = list(instructions(image, 0x2000, 0x2106))
    entry = list(instructions(image, 0x222D, 0x2340))
    stage2 = list(instructions(image, 0x714D + 0x35E, 0x714D + 0x710, 0x1000000 - 0x714D))
    # Only the direct calls in the entry point are evidence of a reference.
    # No execution, retry count, DMA limit, or fallback is inferred here.
    for label, rows in (("package", stage1), ("entry", entry), ("main", stage2)):
        print(f"Beta03 {label} checks:", " ".join(
            f"{pc:x}[{what} {value:#x}]" for pc, what, value in rows
            if label == "package" or (label == "entry" and value in (0x2000, 0x2106, 0x724d, 0x4eb8))
            or (label == "main" and (what == "call" or value < pc))))
    assert any(what == "call" and value == 0x2000 for _, what, value in entry)
    assert any(what == "call" and value == 0x54CB for _, what, value in stage1)


if __name__ == "__main__":
    main()
