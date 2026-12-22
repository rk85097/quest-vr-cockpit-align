"""Build the cockpit toolbar Community package, using the MSFS 2024 panel property schema."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import uuid
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "panel"
NAME = "vr-cockpit-align-panel"
OUTPUT = ROOT / "MSFS-Package" / NAME
# SimBase and InGamePanels property IDs from the simulator's Common propdefs.
SCHEMA = [
    ("SimBase.Document", "ee6fd77b-14bb-497c-ae59-0ccdd90eaa68", -1),
    ("Type", "bdac895e-5ed0-480d-8d09-c4085785c2ff", -1),
    ("version", "e0829420-4fa2-4cb5-82b2-f18b6d0f9256", 8),
    ("Filename", "e714feba-bdca-4d18-865f-ee991266d625", -1),
    ("InGamePanels.InGamePanelDefinition", "50f3ce29-abad-4fa5-83a2-e6f24df78991", -1),
    ("id", "d3a57fc5-deff-4ec9-b84f-dc9b29018ab4", -1),
    ("Name", "5afa22a2-be9a-4bde-886d-a1a072879fda", -1),
    ("url", "68b57d5f-f513-4bd1-b321-615d0acf8d47", -1),
    ("icon", "fbc73bd9-91c7-45e8-9444-3bc75da6651d", -1),
    ("resizeDirections", "57ce7f54-bbe6-446f-bff8-65ce02b53009", 4),
    ("minWidth", "ba3ab7bc-8fe2-4d6b-9729-31831d4252df", 4),
    ("minHeight", "f0ce4d3e-8236-48b2-a5b7-559bec77810a", 4),
    ("defaultWidth", "3242b0d8-a65b-46b1-9fcf-9f4bdf367da6", 4),
    ("defaultHeight", "2fa37e31-3d66-44ee-a95e-fcacc9aa93e5", 4),
    ("defaultTop", "e6e4e1e5-1b55-4883-b1ff-14895c73c2ee", 4),
    ("defaultRight", "44837f1f-018e-4be0-b416-7aa70d2cfb4b", 4),
    ("buttonVisible", "9d9e20fe-ee40-4481-b975-076f58e8e14c", 4),
]
def word(value):
    return struct.pack("<i", value)

def encode_panel(doc):
    table = (ROOT / "third_party/spb/textdecode.bin").read_bytes()
    rows = []
    pos = 0
    for _ in range(256):
        size, = struct.unpack_from("<H", table, pos)
        pos += 2
        rows.append(table[pos:pos + size])
        pos += size
    def string(value):
        raw = value.encode("ascii") + b"\0"
        return word(len(raw)) + bytes(rows[char][i % 250] for i, char in enumerate(raw))
    def field(index, value):
        return word(index) + value
    def group(index, body):
        return field(index, word(len(body) + 4) + body + word(0))
    child = doc.find(SCHEMA[4][0])
    if child is None or set(child.attrib) != {name for name, _, _ in SCHEMA[5:]}:
        raise ValueError("Invalid toolbar registration")
    values = b""
    for i, (name, _, size) in enumerate(SCHEMA[5:], 6):
        value = child.attrib[name]
        if size == -1:
            payload = string(value)
        elif name == "resizeDirections":
            payload = word({"Both": 3}[value])
        elif name == "buttonVisible":
            payload = word({"true": 1, "false": 0}[value])
        else:
            payload = struct.pack("<f", float(value))
        values += field(i, payload)
    header = struct.pack("<H12i", 0xebac, 20, 1, 0, 512, 1, 0, len(SCHEMA) + 1, 0, 0, 0, 0, 0)
    tags = b"".join(uuid.UUID(guid).bytes_le + word(size) for _, guid, size in SCHEMA)
    version = struct.pack("<ii", *map(int, doc.attrib["version"].split(",")))
    body = field(2, string(doc.attrib["Type"])) + field(3, version) + field(4, string(doc.findtext("Filename")))
    return header + tags + group(1, body + group(5, values))

def build():
    doc = ET.parse(SOURCE / "Panel.xml").getroot()
    files = {p.relative_to(SOURCE).as_posix(): p.read_bytes() for p in (SOURCE / "html_ui").rglob("*") if p.is_file()}
    files["InGamePanels/" + doc.findtext("Filename")] = encode_panel(doc)
    entries = [dict(path=k, size=len(v), date=134405568000000000) for k, v in sorted(files.items())]
    manifest = dict(dependencies=[], content_type="MISC", title="VR Cockpit Align", manufacturer="", creator="VR Cockpit Align",
                    package_version="1.4.0", minimum_game_version="1.9.0", total_package_size=str(sum(e["size"] for e in entries)))
    for name, data in [("layout.json", {"content": entries}), ("manifest.json", manifest)]:
        files[name] = (json.dumps(data, indent=2) + "\n").encode()
    for name, data in files.items():
        target = OUTPUT / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    archive = OUTPUT.parent / (NAME + ".zip")
    with zipfile.ZipFile(archive, "w") as bundle:
        for name in sorted(files):
            entry = zipfile.ZipInfo(NAME + "/" + name, (2026, 11, 30, 0, 0, 0))
            bundle.writestr(entry, files[name], compress_type=zipfile.ZIP_DEFLATED)
    print(archive.name, hashlib.sha256(archive.read_bytes()).hexdigest())

if __name__ == "__main__":
    build()
