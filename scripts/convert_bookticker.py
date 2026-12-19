#!/usr/bin/env python3
"""Convert Binance bookTicker data (best bid/ask updates) to a LOBSTAR event file (.lobev).

    python scripts/convert_bookticker.py data/raw/bookTicker/BTCUSDT-bookTicker-2023-06-01.zip out.lobev --max-rows 300000

Each quote update becomes level-set events (concept 02): remove the old price level if the
best price moved, then set the new level's size. The order of the events inside one update is
chosen so the book is never crossed in between. The LAST event of each update carries
id = row number + 1 (all other events carry 0), which lets the C++ feature tool report its
values exactly at update boundaries and be compared row by row with the Python research code.

Needs numpy and pandas (see concepts/03-signal-research/requirements.txt).
"""
import argparse
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "concepts" / "03-signal-research" / "src"))
from lobstar_research import load  # noqa: E402

HEADER = struct.Struct("<8sIIQiIIIddQ")
EVENT_DTYPE = np.dtype([("ts", "<u8"), ("id", "<u8"), ("price", "<i4"), ("qty", "<u4"),
                        ("type", "u1"), ("side", "u1"), ("pad", "V6")])
assert HEADER.size == 64 and EVENT_DTYPE.itemsize == 32
LEVEL_SET = 5
BUY, SELL = 0, 1


def build_events(q: load.Quotes) -> np.ndarray:
    n = len(q)
    ts = q.t_ms.astype(np.uint64) * np.uint64(1_000_000)

    bid_moved = np.zeros(n, bool); ask_moved = np.zeros(n, bool)
    bid_moved[1:] = q.bid_px[1:] != q.bid_px[:-1]
    ask_moved[1:] = q.ask_px[1:] != q.ask_px[:-1]
    old_bid = np.concatenate([[0], q.bid_px[:-1]]); old_ask = np.concatenate([[0], q.ask_px[:-1]])

    # Four possible events per row, in the order that never crosses the book:
    # if the ask moved up, change the ask side first; otherwise the bid side first.
    ask_up = np.zeros(n, bool); ask_up[1:] = q.ask_px[1:] > q.ask_px[:-1]

    def slot(kind):
        # returns (valid, side, price, qty) for each of the four event kinds
        if kind == "bid_rm":  return bid_moved, BUY, old_bid, np.zeros(n, np.uint32)
        if kind == "bid_set": return np.ones(n, bool), BUY, q.bid_px, q.bid_qty.astype(np.uint32)
        if kind == "ask_rm":  return ask_moved, SELL, old_ask, np.zeros(n, np.uint32)
        return np.ones(n, bool), SELL, q.ask_px, q.ask_qty.astype(np.uint32)

    order_ask_first = ["ask_rm", "ask_set", "bid_rm", "bid_set"]
    order_bid_first = ["bid_rm", "bid_set", "ask_rm", "ask_set"]

    valid = np.zeros((n, 4), bool)
    side = np.zeros((n, 4), np.uint8)
    price = np.zeros((n, 4), np.int32)
    qty = np.zeros((n, 4), np.uint32)
    for j in range(4):
        for first, order in ((ask_up, order_ask_first), (~ask_up, order_bid_first)):
            v, s, p, qq = slot(order[j])
            sel = first
            valid[sel, j] = v[sel]; side[sel, j] = s; price[sel, j] = p[sel]; qty[sel, j] = qq[sel]

    flat = valid.reshape(-1)
    count_per_row = valid.sum(axis=1)
    last_slot_of_row = np.cumsum(count_per_row) - 1                  # index in the filtered stream
    ev = np.zeros(int(flat.sum()), EVENT_DTYPE)
    ev["ts"] = np.repeat(ts, count_per_row)
    ev["type"] = LEVEL_SET
    ev["side"] = side.reshape(-1)[flat]
    ev["price"] = price.reshape(-1)[flat]
    ev["qty"] = qty.reshape(-1)[flat]
    ev["id"][last_slot_of_row] = np.arange(1, n + 1, dtype=np.uint64)
    return ev


def write_file(ev: np.ndarray, q: load.Quotes, path: Path, margin: int = 200) -> None:
    lo = int(min(q.bid_px.min(), q.ask_px.min())) - margin
    hi = int(max(q.bid_px.max(), q.ask_px.max())) + margin
    num_levels = hi - lo + 1
    header = HEADER.pack(b"LOBEV001", 1, 32, len(ev), lo, num_levels, 2 * num_levels, 0,
                         load.TICK, load.LOT, 0)
    with open(path, "wb") as f:
        f.write(header)
        ev.tofile(f)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("input", help="bookTicker .zip or .csv")
    ap.add_argument("output")
    ap.add_argument("--max-rows", type=int, default=0, help="use only the first N updates (0 = all)")
    a = ap.parse_args()
    q = load.read_quotes(Path(a.input), nrows=a.max_rows or None)
    ev = build_events(q)
    write_file(ev, q, Path(a.output))
    print(f"{len(q):,} updates -> {len(ev):,} events, {Path(a.output).stat().st_size / 1e6:.1f} MB"
          + (f"  ({q.dropped_rows} malformed rows dropped)" if q.dropped_rows else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
