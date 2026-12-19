#!/usr/bin/env python3
"""Download Binance public daily data files (data.binance.vision) and verify checksums.

Standard library only. No account or key is needed.

    python scripts/fetch_binance.py --symbol BTCUSDT --start 2023-06-01 --days 10

Files go to data/raw/<kind>/ (ignored by git). Existing verified files are skipped, so the
command can be re-run safely after an interruption. Each file is checked against the
.CHECKSUM file published next to it.

Data terms: the files are published under Binance's data terms (non-commercial licence).
Use them for research and learning, do not redistribute them, and credit the source.
"""
import argparse
import datetime as dt
import hashlib
import sys
import urllib.error
import urllib.request
from pathlib import Path

BASE = "https://data.binance.vision/data/futures/um/daily"
KINDS = ("bookTicker", "aggTrades")


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def fetch_text(url: str) -> str:
    with urllib.request.urlopen(url, timeout=60) as r:
        return r.read().decode()


def expected_checksum(url: str) -> str:
    """The .CHECKSUM file holds '<sha256>  <file name>'."""
    return fetch_text(url + ".CHECKSUM").split()[0].lower()


def download(url: str, dest: Path) -> None:
    tmp = dest.with_suffix(dest.suffix + ".part")
    with urllib.request.urlopen(url, timeout=120) as r, open(tmp, "wb") as f:
        while True:
            block = r.read(1 << 20)
            if not block:
                break
            f.write(block)
    tmp.replace(dest)


def fetch_one(kind: str, symbol: str, day: dt.date, out_dir: Path) -> str:
    name = f"{symbol}-{kind}-{day.isoformat()}.zip"
    url = f"{BASE}/{kind}/{symbol}/{name}"
    dest = out_dir / kind / name
    dest.parent.mkdir(parents=True, exist_ok=True)
    try:
        want = expected_checksum(url)
    except urllib.error.HTTPError as e:
        return f"missing  {name} (HTTP {e.code})"
    if dest.exists() and sha256_of(dest) == want:
        return f"have     {name}"
    download(url, dest)
    got = sha256_of(dest)
    if got != want:
        dest.unlink()
        return f"BAD CHECKSUM {name}"
    return f"ok       {name}  {dest.stat().st_size / 1e6:.1f} MB"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--symbol", default="BTCUSDT")
    ap.add_argument("--start", required=True, help="first day, YYYY-MM-DD")
    ap.add_argument("--days", type=int, default=1)
    ap.add_argument("--kinds", nargs="+", default=list(KINDS), choices=KINDS)
    ap.add_argument("--out", default="data/raw")
    a = ap.parse_args()

    start = dt.date.fromisoformat(a.start)
    bad = 0
    for i in range(a.days):
        day = start + dt.timedelta(days=i)
        for kind in a.kinds:
            msg = fetch_one(kind, a.symbol, day, Path(a.out))
            print(msg, flush=True)
            bad += msg.startswith(("BAD", "missing"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
