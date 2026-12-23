"""Inspect the pinned Beta03 loader without printing or shipping firmware bytes.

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
        elif op in (52, 53) and word & 7 in (2, 6):
            comparison = "!=" if word & 4 else "=="
            right = str(signed(src, 5)) if op == 52 else f"r{src}"
            yield address, f"r{dest}{comparison}{right}", address + signed((word >> 3) & 8191, 13)
        elif op == 53 and word & 7 in (3, 7):
            yield address, "unless-flag" if word & 4 else "if-flag", address + signed((word >> 3) & 0x7fffff, 23)
        elif op == 48 and word & 31 == 1:
            yield address, f"r{dest} high word", (word >> 5) & 65535
        elif op in (1, 37):
            value = word & (8191 if op == 1 else 31)
            if value in (1, 0x40, 0x41, 0x100):
                yield address, f"r{dest} high word", value
        elif op in (3, 59) and word & 3 == 2:
            delta = signed(word & (252 if op == 3 else 65532), 8 if op == 3 else 16)
            if delta in (0, 12, 20, 32):
                yield address, f"r{dest} word from r{src} offset", delta
        elif op in (3, 59) and word & 3 == 0:
            delta = signed(word & (252 if op == 3 else 65532), 8 if op == 3 else 16)
            yield address, f"store r{dest} via r{src}", delta
        elif op == 34:
            yield address, f"r{dest} copy register", src
        elif op == 38:
            yield address, f"r{dest} constant", signed(src, 5)
        elif op == 35 or (op == 16 and word & 7 == 4):
            base = dest if op == 35 else src
            more = src if op == 35 else (word >> 3) & 31
            yield address, f"r{dest} add r{base} and register", more
        elif op in (7, 39, 63):
            bits = {7: 8, 39: 5, 63: 16}[op]
            delta = signed(word & ((1 << bits) - 1), bits)
            if 0x2010 <= address < 0x2063 or delta in (4, 32, 0x724d, 0x4eb8):
                yield address, f"r{dest} adds to r{dest if op == 39 else src}", delta
        elif op in (20, 50):
            value = word & (255 if op == 20 else 65535)
            if 0x2010 <= address < 0x2063 or value in (4, 32, 0x724d, 0x4eb8):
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
    # These checks bind the arithmetic model to specific independent observations,
    # without assuming the DMA transfer width, timeout behavior or boot result.
    assert sha256(image[:65536]).hexdigest() == "5386154b866963e0f354c37605709d186f5c7eae9432401b1ac63eb80f43885b"
    assert (0x231E, "call", 0x2000) in entry
    assert (0x232E, "r4 adds to r4", 0x724D) in entry
    assert (0x2336, "r5 adds to r5", 0x4EB8) in entry
    assert (0x233A, "call", 0x2106) in entry
    assert (0x202D, "r4 word from r7 offset", 0x20) in stage1
    assert (0x2030, "r3 high word", 0x40) in stage1
    assert (0x2033, "r4 adds to r4", 4) in stage1
    assert (0x2042, "call", 0x54CB) in stage1
    assert (0x2048, "r3!=0", 0x2057) in stage1
    assert (0x100039A, "r7 word from r25 offset", 0) in stage2
    assert (0x10003A0, "r24 word from r25 offset", 0x0C) in stage2
    assert (0x10004B7, "r27 word from r25 offset", 0x14) in stage2
    print("Beta03 first 64 KiB, package length addition, CRC helper call and application field loads passed.")
    # Trace only address formation around the package length and the result
    # branch. A backward edge alone does not establish what the chip retries.
    for pc, what, value in stage1:
        if 0x2014 <= pc < 0x202d or 0x2045 <= pc < 0x2063:
            print(f"Package selection evidence at {pc:#x}: {what} {value:#x}")
    for pc, what, value in stage2:
        if "r27" in what and ("==" in what or "!=" in what):
            print(f"Application comparison at {pc:#x}: {what} branches to {value:#x}")
        if value < 0x10004b7 <= pc and 0x1000000 <= value and what != "call":
            print(f"Earlier application block referenced from {pc:#x} to {value:#x}")


if __name__ == "__main__":
    main()
