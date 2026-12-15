"""Offline research fixtures. Only the explicit --fetch option allows HTTP.
Use complete local Zenodo archives if available. Otherwise retrieve selected
members with byte ranges and check them against ZIP CRC and SHA-256.
"""
import argparse
import hashlib
import io
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import warnings
import zipfile
import zlib
import numpy as np
from scipy.io.wavfile import read, WavFileWarning
from scipy.signal import resample_poly

DIR = Path(__file__).resolve().parent
CACHE = Path(os.getenv("LABDATA", DIR.parent / "build" / "corpus"))
MANIFEST = json.loads((DIR / "recordings.json").read_text())
RATE = 48000


def audio(name):
    return np.load(CACHE / (name + ".npy"), mmap_mode="r", allow_pickle=False)


def member(meta, archives, fetch):
    path = archives / meta["archive"]
    if path.is_file():
        with zipfile.ZipFile(path) as z:
            return z.read(meta["path"])
    if not fetch:
        raise FileNotFoundError(f"Missing {path}. Supply archive or use --fetch.")
    # The central directory offsets refer to the immutable, versioned record.
    url = f"https://zenodo.org/records/{meta['record']}/files/{meta['archive']}"
    start, size = meta["offset"], meta["size"]
    buf = subprocess.check_output([
        "curl", "--fail", "--silent", "--show-error", "--location", "--retry", "4",
        "--retry-delay", "3", "--max-time", "240", "--max-filesize", str(size + 2048),
        "--range", f"{start}-{start + size + 2047}", url])
    if buf[:4] != b"PK\x03\x04" or struct.unpack_from("<H", buf, 8)[0] != 8:
        raise ValueError("Need a Range-capable mirror or complete ZIP archive")
    n, extra = struct.unpack_from("<HH", buf, 26)
    if buf[30:30+n].decode() != meta["path"]:
        raise ValueError("Mismatched ZIP member")
    skip = 30+n+extra
    return zlib.decompress(buf[skip:skip+size], -15)


def ingest(item, archives, fetch):
    name, m = item
    target = CACHE / (name + ".npy")
    if target.exists() and m.get("pcm") and digest(target) == m["pcm"]:
        return
    raw = member(m, archives, fetch)
    if len(raw) != m["length"] or f"{zlib.crc32(raw):08x}" != m["crc"]:
        raise ValueError("Wrong archive or corrupt WAV " + name)
    sha = hashlib.sha256(raw).hexdigest()
    if m.get("sha256", sha) != sha:
        raise ValueError("Wrong SHA256 for " + name)
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", WavFileWarning)
        sr, x = read(io.BytesIO(raw))
    if x.ndim > 1:
        x = x[:, 0]
    y = x.astype(np.float64)
    if x.dtype.kind == "i":
        y /= float(1 << (8*x.dtype.itemsize-1))
    if sr != RATE:
        g = math.gcd(sr, RATE)
        y = resample_poly(y, RATE//g, sr//g)
    # Keep at most the first minute per member, well beyond all fixtures.
    y = y[:60*RATE].astype("<f4")
    if not np.isfinite(y).all() or np.max(abs(y)) < .001:
        raise ValueError("Invalid recording " + name)
    np.save(target, y)
    print(name, sha, digest(target), sr, round(len(y)/RATE, 3), flush=True)


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def verify(selection):
    hashes = {}
    for name, m in selection.items():
        path = CACHE / (name + ".npy")
        if not path.is_file():
            raise FileNotFoundError(path)
        h = digest(path)
        if m.get("pcm", h) != h:
            raise ValueError(f"PCM differs for {name}. Use the pinned numerical stack.")
        if h in hashes:
            raise ValueError(f"Duplicated signal {name} and {hashes[h]}")
        hashes[h] = name
    print(len(hashes), "distinct recordings verified")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--archives", type=Path, default=CACHE)
    cli.add_argument("--fetch", action="store_true")
    cli.add_argument("--split", choices=["train", "dev", "test"])
    cli.add_argument("--training", action="store_true",
                     help="Only the 13 train and 3 development DI files required by train.py")
    cli.add_argument("--verify", action="store_true")
    args = cli.parse_args()
    if args.training and args.split:
        cli.error("--training and --split are mutually exclusive")
    CACHE.mkdir(parents=True, exist_ok=True)
    selected = {n: m for n, m in MANIFEST.items() if not args.split or m["split"] == args.split}
    if args.training:
        selected = {n: m for n, m in selected.items()
                    if n.endswith("-di") and m["record"] == 14963133 and m["split"] != "test"}
        if len(selected) != 16:
            raise ValueError("Incomplete training manifest")
    if not args.verify:
        for item in selected.items():
            ingest(item, args.archives, args.fetch)
    verify(selected)
