#!/usr/bin/env python3
"""Check that the research features equal the C++ engine's features on real data.

Step 1 (any shell):   python scripts/convert_bookticker.py <bookTicker.zip> data/xcheck.lobev --max-rows 300000
Step 2 (Linux/WSL):   build/concepts/02-replay-latency/feature_dump data/xcheck.lobev data/xcheck.bin
Step 3:               python concepts/03-signal-research/tools/compare_cpp_features.py <bookTicker.zip> data/xcheck.bin --max-rows 300000

The C++ side rebuilt the book from level-set events and read its best bid/ask; this script
computes the same quantities straight from the CSV rows. Every update must agree on the best
prices and sizes exactly, and on mid, imbalance and microprice to floating point accuracy.
"""
import argparse
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
from lobstar_research import features, load  # noqa: E402

RECORD = np.dtype([("row", "<u8"), ("bid", "<i4"), ("ask", "<i4"), ("bid_qty", "<u8"), ("ask_qty", "<u8"),
                   ("mid", "<f8"), ("imbalance", "<f8"), ("microprice", "<f8")])
assert RECORD.itemsize == 56


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("zip")
    ap.add_argument("dump")
    ap.add_argument("--max-rows", type=int, default=0)
    a = ap.parse_args()

    q = load.read_quotes(Path(a.zip), nrows=a.max_rows or None)
    cpp = np.fromfile(a.dump, dtype=RECORD)
    print(f"python rows: {len(q):,}   C++ records: {len(cpp):,}")
    if len(cpp) != len(q):
        print("FAIL: record count differs")
        return 1
    if not np.array_equal(cpp["row"], np.arange(len(q))):
        print("FAIL: row numbers do not line up")
        return 1

    exact = {
        "bid price": np.array_equal(cpp["bid"], q.bid_px),
        "ask price": np.array_equal(cpp["ask"], q.ask_px),
        "bid size": np.array_equal(cpp["bid_qty"], q.bid_qty),
        "ask size": np.array_equal(cpp["ask_qty"], q.ask_qty),
    }
    py_mid = (q.bid_px + q.ask_px) / 2.0
    py_imb = features.imbalance(q.bid_qty, q.ask_qty)
    py_micro = features.micro_offset(q.bid_px, q.ask_px, q.bid_qty, q.ask_qty) + py_mid   # absolute microprice
    close = {
        "mid": np.max(np.abs(cpp["mid"] - py_mid)),
        "imbalance": np.max(np.abs(cpp["imbalance"] - py_imb)),
        "microprice": np.max(np.abs(cpp["microprice"] - py_micro)),
    }
    ok = True
    for k, v in exact.items():
        print(f"  {k:<11} exact match: {v}")
        ok &= bool(v)
    for k, v in close.items():
        print(f"  {k:<11} max abs difference: {v:.3e}")
        ok &= v < 1e-6
    print("MATCH" if ok else "MISMATCH")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
