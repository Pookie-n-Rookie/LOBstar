#!/usr/bin/env python3
"""Convert Binance bookTicker (best bid/ask updates), optionally with aggTrades, to a LOBSTAR event file.

    python scripts/convert_bookticker.py data/raw/bookTicker/BTCUSDT-bookTicker-2023-06-01.zip out.lobev \
        [--trades data/raw/aggTrades/BTCUSDT-aggTrades-2023-06-01.zip] [--max-rows 300000]

Each quote update becomes level-set events (concept 02): remove the old price level if the
best price moved, then set the new level's size. The order of the events inside one update is
chosen so the book is never crossed in between. The LAST event of each update carries
id = row number + 1 (all other events carry 0). Consumers use that mark to know "this update is
complete" (the C++ feature tool and the market maker both do).

With --trades, each aggregated trade becomes a Trade event (type 6, side = aggressor side:
0 buyer, 1 seller). Trades and quotes are merged by time. At the SAME timestamp a trade is
placed BEFORE the quote update, because the trade is what changes the displayed size.
The file is written in chunks, so a full day (about 23 million events) fits in little memory.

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
LEVEL_SET, TRADE = 5, 6
BUY, SELL = 0, 1
CHUNK_ROWS = 1_000_000


def quote_events(q: load.Quotes, lo: int, hi: int) -> np.ndarray:
    """Events for quote rows lo..hi-1. Row 0 of the whole series has no predecessor."""
    n = hi - lo
    sl = slice(lo, hi)
    bid_px, ask_px = q.bid_px[sl], q.ask_px[sl]
    prev = slice(max(lo - 1, 0), hi - 1) if lo > 0 else None
    old_bid = np.empty(n, np.int64); old_ask = np.empty(n, np.int64)
    if prev is not None:
        old_bid[:] = q.bid_px[prev]; old_ask[:] = q.ask_px[prev]
        bid_moved = old_bid != bid_px; ask_moved = old_ask != ask_px
    else:
        old_bid[0] = old_ask[0] = 0
        old_bid[1:] = q.bid_px[lo:hi - 1]; old_ask[1:] = q.ask_px[lo:hi - 1]
        bid_moved = np.concatenate([[False], old_bid[1:] != bid_px[1:]])
        ask_moved = np.concatenate([[False], old_ask[1:] != ask_px[1:]])
    ask_up = ask_moved & (ask_px > old_ask)
    ts = q.t_ms[sl].astype(np.uint64) * np.uint64(1_000_000)

    def slot(kind):
        if kind == "bid_rm":  return bid_moved, BUY, old_bid, np.zeros(n, np.uint32)
        if kind == "bid_set": return np.ones(n, bool), BUY, bid_px, q.bid_qty[sl].astype(np.uint32)
        if kind == "ask_rm":  return ask_moved, SELL, old_ask, np.zeros(n, np.uint32)
        return np.ones(n, bool), SELL, ask_px, q.ask_qty[sl].astype(np.uint32)

    # If the ask moved up change the ask side first, otherwise the bid side first: never crossed.
    ask_first = ["ask_rm", "ask_set", "bid_rm", "bid_set"]
    bid_first = ["bid_rm", "bid_set", "ask_rm", "ask_set"]
    valid = np.zeros((n, 4), bool); side = np.zeros((n, 4), np.uint8)
    price = np.zeros((n, 4), np.int32); qty = np.zeros((n, 4), np.uint32)
    for j in range(4):
        for sel, order in ((ask_up, ask_first), (~ask_up, bid_first)):
            v, s, p, qq = slot(order[j])
            valid[sel, j] = v[sel]; side[sel, j] = s; price[sel, j] = p[sel]; qty[sel, j] = qq[sel]

    flat = valid.reshape(-1)
    count = valid.sum(axis=1)
    last = np.cumsum(count) - 1
    ev = np.zeros(int(flat.sum()), EVENT_DTYPE)
    ev["ts"] = np.repeat(ts, count)
    ev["type"] = LEVEL_SET
    ev["side"] = side.reshape(-1)[flat]
    ev["price"] = price.reshape(-1)[flat]
    ev["qty"] = qty.reshape(-1)[flat]
    ev["id"][last] = np.arange(lo + 1, hi + 1, dtype=np.uint64)
    return ev


def trade_events(tr: load.Trades, t_lo_ms: int, t_hi_ms: int | None) -> np.ndarray:
    """Trade events with t_lo_ms <= time < t_hi_ms (None = no upper bound)."""
    a = np.searchsorted(tr.t_ms, t_lo_ms, side="left")
    b = len(tr.t_ms) if t_hi_ms is None else np.searchsorted(tr.t_ms, t_hi_ms, side="left")
    ev = np.zeros(b - a, EVENT_DTYPE)
    ev["ts"] = tr.t_ms[a:b].astype(np.uint64) * np.uint64(1_000_000)
    ev["price"] = tr.px[a:b]
    ev["qty"] = tr.qty[a:b]
    ev["type"] = TRADE
    ev["side"] = np.where(tr.sign[a:b] > 0, BUY, SELL)
    return ev


def merge_sorted(trades: np.ndarray, quotes: np.ndarray) -> np.ndarray:
    """Merge by time; at equal time trades come first; order inside each input is kept."""
    both = np.concatenate([trades, quotes])
    key = both["ts"] * np.uint64(2) + np.concatenate([np.zeros(len(trades), np.uint64), np.ones(len(quotes), np.uint64)])
    return both[np.argsort(key, kind="stable")]


def convert(q: load.Quotes, tr: load.Trades | None, path: Path, margin: int = 200) -> tuple[int, int]:
    lo_px = int(min(q.bid_px.min(), q.ask_px.min())) - margin
    hi_px = int(max(q.bid_px.max(), q.ask_px.max())) + margin
    num_levels = hi_px - lo_px + 1
    total = 0
    with open(path, "wb") as f:
        f.write(b"\0" * HEADER.size)
        n = len(q)
        lo = 0
        while lo < n:
            hi = min(lo + CHUNK_ROWS, n)
            # Never split one millisecond across chunks, or a trade at that millisecond could be
            # written after some of that millisecond's quote events.
            hi = int(np.searchsorted(q.t_ms, q.t_ms[hi - 1], side="right"))
            qe = quote_events(q, lo, hi)
            if tr is not None:
                # Trades from the first quote time (chunk 0: from the beginning) up to the next chunk's first quote.
                t_from = 0 if lo == 0 else int(q.t_ms[lo])
                t_to = None if hi == n else int(q.t_ms[hi])
                te = trade_events(tr, t_from, t_to)
                out = merge_sorted(te, qe)
            else:
                out = qe
            out.tofile(f)
            total += len(out)
            lo = hi
        f.seek(0)
        f.write(HEADER.pack(b"LOBEV001", 1, 32, total, lo_px, num_levels, 2 * num_levels, 0,
                            load.TICK, load.LOT, 0))
    return total, n


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("input", help="bookTicker .zip or .csv")
    ap.add_argument("output")
    ap.add_argument("--trades", help="aggTrades .zip or .csv to merge in")
    ap.add_argument("--max-rows", type=int, default=0, help="use only the first N quote updates (0 = all)")
    a = ap.parse_args()
    q = load.read_quotes(Path(a.input), nrows=a.max_rows or None)
    tr = load.read_trades(Path(a.trades)) if a.trades else None
    total, n = convert(q, tr, Path(a.output))
    print(f"{n:,} updates -> {total:,} events, {Path(a.output).stat().st_size / 1e6:.1f} MB"
          + (f"  ({q.dropped_rows} malformed quote rows dropped)" if q.dropped_rows else "")
          + (f"  ({tr.dropped_rows} malformed trade rows dropped)" if tr is not None and tr.dropped_rows else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
