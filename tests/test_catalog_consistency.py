"""Fail if the Swift catalog, C scaler authorization table, and manifest drift."""
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[1]
manifest = json.loads((ROOT / "config/firmware-catalog.json").read_text())["firmware"]

swift = (ROOT / "src/FirmwareCatalog.swift").read_text()
swift_rows = {}
pattern = re.compile(
    r'\.init\(id: "([^"]+)".*?sha256: "([0-9a-f]{64})".*?byteCount: (\d+), models: \[([^\]]*)\]\)'
)
for match in pattern.finditer(swift):
    ident, sha, size, raw_models = match.groups()
    models = re.findall(r'"([^"]+)"', raw_models)
    component = "hub" if ident.startswith("hub-") else "pd" if ident.startswith("pd-") else "scaler"
    swift_rows[ident] = {
        "id": ident, "component": component, "sha256": sha,
        "byteCount": int(size), "models": models, "installable": True,
    }

expected_swift = {row["id"]: row for row in manifest if row["installable"]}
assert swift_rows == expected_swift, (
    "FirmwareCatalog.swift differs from config/firmware-catalog.json\n"
    f"Swift: {swift_rows}\nManifest: {expected_swift}"
)

header = (ROOT / "src/known-firmware.h").read_text()
bits = {
    "SP_MODEL_D03": "ES07D03",
    "SP_MODEL_DC9": "ES07DC9",
    "SP_MODEL_E30": "ES07E30",
    "SP_MODEL_D02": "ES07D02",
}
c_rows = {}
for sha, mask, installable in re.findall(r'\{"([0-9a-f]{64})", ([^,]+), (true|false)\}', header):
    models = [model for token, model in bits.items() if token in mask]
    c_rows[sha] = {"models": models, "installable": installable == "true"}

expected_c = {
    row["sha256"]: {"models": row["models"], "installable": row["installable"]}
    for row in manifest if row["component"] == "scaler"
}
assert c_rows == expected_c, (
    "known-firmware.h differs from config/firmware-catalog.json\n"
    f"C: {c_rows}\nManifest: {expected_c}"
)

# The first-update pair narrows the target to the existing catalog entry.
# A factory digest must never become an installable or restorable image.
limits = (ROOT / "src/spectrum.h").read_text()
beta = expected_swift["beta03"]
assert f'#define SP_BETA03_SHA256 "{beta["sha256"]}"' in limits
assert f'#define SP_BETA03_SIZE {hex(beta["byteCount"])}u' in limits
factory = re.search(r'#define SP_V107_SHA256 "([0-9a-f]{64})"', limits)[1]
assert factory == "f39c7e1ed524d18b758064d50580d384a6420110289152d3602c749f5f66d0e2"
assert factory not in c_rows and factory not in swift
prompts = (ROOT / "src/first-update.c").read_text()
workflow = (ROOT / "src/UpdateWorkflow.swift").read_text()
required_prompts = re.findall(r'tell\("((?:Power cycle:|Monitor detected again|V107 stopped before programming)[^"]+)"\)', prompts)
assert len(required_prompts) == 5
# These arrive in the middle of a write. A prompt the app does not know would
# leave the user waiting without an instruction.
session = re.findall(r'tell\("([^"]+)"\)', (ROOT / "src/write-session.c").read_text())
assert len(session) == 5
for line in required_prompts + [text for text in session if not text.startswith("Flash access refused by the running firmware.")]:
    assert line in workflow, line
engine = (ROOT / "src/main.c").read_text()
for line in ("FW2 is incomplete.", "FW2 appears blank.", "Current FW2 validation failed:", "The factory copy (FW1) is not a complete image",
             "The factory copy (FW1) belongs to another model", "needs no repair", "FW2 holds complete firmware outside the catalog,",
             "does not hold unlisted firmware"):
    assert line in engine and line.replace("The factory", "factory") in workflow, line
assert '"custom, modified Beta03"' in engine and "Stock release: custom, modified Beta03" in swift

print(f"Catalog consistency passed: {len(swift_rows)} installable releases and {len(c_rows)} scaler authorization profiles.")
