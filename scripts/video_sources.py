"""Source archives for the dynamically loaded video plugin in the pinned Windows wheel."""
from hashlib import sha256
from pathlib import Path
import subprocess
from zipfile import ZIP_STORED

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "BarcodeEdition/build/video-sources"
ARCHIVES = (
    ("ffmpeg-4.4.6.tar.xz", "https://ffmpeg.org/releases/ffmpeg-4.4.6.tar.xz",
     "2290461f467c08ab801731ed412d8e724a5511d6c33173654bd9c1d2e25d0617"),
    ("libvpx-1.15.2.tar.gz", "https://codeload.github.com/webmproject/libvpx/tar.gz/refs/tags/v1.15.2",
     "26fcd3db88045dee380e581862a6ef106f49b74b6396ee95c2993a260b4636aa"),
    ("aom-3.12.1.tar.gz", "https://storage.googleapis.com/aom-releases/libaom-3.12.1.tar.gz",
     "9e9775180dec7dfd61a79e00bda3809d43891aee6b2e331ff7f26986207ea22e"),
)


def sources():
    CACHE.mkdir(parents=True, exist_ok=True)
    yield ROOT / "licenses/OpenCV-build-sources.zip"
    for name, url, digest in ARCHIVES:
        path = CACHE / name
        if not path.exists() or sha256(path.read_bytes()).hexdigest() != digest:
            tmp = path.with_suffix(".download")
            subprocess.run(["curl.exe", "-fsSL", "--retry", "2", "-o", str(tmp), url], check=True)
            if sha256(tmp.read_bytes()).hexdigest() != digest:
                raise ValueError(f"Incorrect source archive digest for {name}")
            tmp.replace(path)
        yield path


def add_sources(out, files):
    for path in files:
        out.write(path, "licenses/sources/" + path.name, compress_type=ZIP_STORED)
