"""Assemble an allowlisted Windows release from a packaged companion."""
import hashlib
import json
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
from video_sources import add_sources, sources

ROOT = Path(__file__).resolve().parents[1]
EDITION = ROOT / "BarcodeEdition"
EXE = "Barcode Cockpit Align.exe"
ZIP = "Cockpit-Align-Windows-x64.zip"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def bundle_info():
    binary = (EDITION / EXE).read_bytes()
    payload = EDITION / "build/payload.zip"
    data = payload.read_bytes()
    bundle_id = sha(data)[:20]
    if data not in binary or bundle_id.encode("utf-16le") not in binary:
        raise ValueError("Rebuild the launcher and its payload together before packaging.")
    with ZipFile(payload) as archive:
        files = {p: sha(archive.read("_internal/" + p)) for p in (
            "docs/vr-cockpit-align-qr.zip", "output/Cockpit-QR-Test.apk",
            "output/CockpitAlignQRLayer.dll", "output/CockpitSimClient.dll",
            "output/SeatTrial.exe", "output/FocusWatch.exe", "output/StageCapture.exe",
            "tools/adb/adb.exe", "tools/adb/AdbWinApi.dll", "tools/adb/AdbWinUsbApi.dll")}
    return dict(id=bundle_id, exe=sha(binary), files=files)


def build():
    bundle = bundle_info()
    source_files = list(sources())
    dest = ROOT / "release"
    dest.mkdir(exist_ok=True)
    path = dest / ZIP
    with ZipFile(path, "w", ZIP_DEFLATED, compresslevel=6) as out:
        out.write(EDITION / EXE, EXE)
        add_sources(out, source_files)
        out.writestr("setup/bundle.json", json.dumps(bundle, indent=2))
        out.write(ROOT / "installer/Setup.ps1", "setup/Setup.ps1")
        for name in ["Install.bat", "Uninstall.bat"]:
            out.writestr(name, (ROOT / "installer" / name).read_text().replace("\n", "\r\n"))
        for name in ["README.md", "LICENSE", "THIRD_PARTY_NOTICES.md",
                     "docs/BUILD.md", "print/Cockpit-QR-A.pdf", "print/Cockpit-QR-B.pdf",
                     "print/Cockpit-Wall-Targets-A4.pdf", "print/Cockpit-QR-A.3mf", "print/Cockpit-QR-B.3mf",
                     "third_party/json/LICENSE.MIT", "third_party/openxr/LICENSE", "third_party/spb/LICENSE"]:
            out.write(ROOT / name, name)
        for f in sorted((ROOT / "licenses").glob("*.txt")):
            out.write(f, f.relative_to(ROOT).as_posix())
    with ZipFile(path) as out:
        if out.testzip() or sha(out.read(EXE)) != bundle["exe"]:
            raise ValueError("Release archive verification failed")
    digest = sha(path.read_bytes())
    (dest / (ZIP + ".sha256")).write_text(f"{digest}  {ZIP}\n", encoding="ascii")
    print(path, digest)


if __name__ == "__main__":
    build()
