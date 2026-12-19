#!/usr/bin/env python3
"""Convert a recording from record_feed.py into the binary event file (.lobev).

    python scripts/convert_feed.py data/btcusdt.jsonl data/btcusdt.lobev --tick 0.1 --window 20000

What it does:
  1. Synchronises depth updates with the REST snapshot using Binance's documented rules:
       - drop updates whose final id u <= lastUpdateId
       - the first kept update must satisfy U <= lastUpdateId + 1 <= u
       - every later update must start exactly at the previous u + 1
     At the first gap it stops and says so (data after a gap cannot be trusted).
  2. Prices become integer ticks. If --tick is coarser than the exchange's own tick, nearby
     price levels are merged into one bucket (bids round down, asks round up, so the book
     never crosses because of rounding). Bucket totals are tracked exactly.
  3. Quantities become integer lots (--qty-unit).
  4. Writes LevelSet events for the snapshot, LevelSet events for each update, and Trade
     events for each aggregated trade. The event clock is the local receive time.

Events outside the price window are dropped and counted, because the C++ order book uses
a fixed price window around the opening price.

File layout (must match concepts/02-replay-latency/include/lobstar/events.hpp):
  header 64 bytes : <8sIIQiIIIddQ   magic, version, event_size, event_count, min_price,
                                    num_levels, max_orders, reserved, tick_size, qty_unit, reserved
  event  32 bytes : <QQiIBB6x       ts_ns, id, price, qty, type, side, padding
"""

import argparse
import json
import struct
import sys
from decimal import ROUND_CEILING, ROUND_FLOOR, ROUND_HALF_UP, Decimal

HEADER = struct.Struct("<8sIIQiIIIddQ")
EVENT = struct.Struct("<QQiIBB6x")
assert HEADER.size == 64 and EVENT.size == 32

MAGIC = b"LOBEV001"
VERSION = 1
LEVEL_SET, TRADE = 5, 6
BUY, SELL = 0, 1
U32_MAX = 0xFFFFFFFF
I32_MIN, I32_MAX = -(2**31), 2**31 - 1


class ConvertError(Exception):
    pass


def load(path):
    meta, snapshot, msgs = None, None, []
    with open(path, "r", encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            try:
                obj = json.loads(line)
            except json.JSONDecodeError as e:
                raise ConvertError(f"line {n}: not valid JSON ({e})")
            if "meta" in obj:
                meta = obj["meta"]
            elif obj.get("src") == "snapshot":
                snapshot = obj
            elif obj.get("src") == "ws":
                msgs.append(obj)
    if snapshot is None:
        raise ConvertError("recording has no snapshot")
    return meta, snapshot, msgs


class Book:
    """Tracks exchange price levels and the merged tick buckets built from them."""

    def __init__(self, tick: Decimal, qty_unit: Decimal):
        self.tick = tick
        self.qty_unit = qty_unit
        self.native = {BUY: {}, SELL: {}}   # exchange price (Decimal) -> lots
        self.bucket = {BUY: {}, SELL: {}}   # tick bucket (int)         -> total lots
        self.clamped = 0

    def lots(self, qty_str: str) -> int:
        v = int((Decimal(qty_str) / self.qty_unit).to_integral_value(ROUND_HALF_UP))
        if v > U32_MAX:
            self.clamped += 1
            v = U32_MAX
        return v

    def bucket_of(self, side: int, price: Decimal) -> int:
        mode = ROUND_FLOOR if side == BUY else ROUND_CEILING
        return int((price / self.tick).to_integral_value(mode))

    def set_level(self, side: int, price_str: str, qty_str: str):
        """Applies one exchange level update. Returns (bucket, new bucket total) or None if nothing changed."""
        price = Decimal(price_str)
        new = self.lots(qty_str)
        old = self.native[side].get(price, 0)
        if new == old:
            return None
        if new == 0:
            del self.native[side][price]
        else:
            self.native[side][price] = new
        b = self.bucket_of(side, price)
        total = self.bucket[side].get(b, 0) + (new - old)
        if total <= 0:
            self.bucket[side].pop(b, None)
            total = 0
        else:
            self.bucket[side][b] = total
        return b, min(total, U32_MAX)


def convert(in_path, out_path, tick_str="0.1", qty_unit_str="0.00001", window=20000, quiet=False):
    tick, qty_unit = Decimal(tick_str), Decimal(qty_unit_str)
    meta, snap, msgs = load(in_path)
    s = snap["msg"]
    last_id = int(s["lastUpdateId"])

    book = Book(tick, qty_unit)
    stats = {"snapshot_levels": 0, "depth_updates": 0, "trades": 0, "dropped_out_of_window": 0,
             "skipped_old_updates": 0, "gap": None}

    # Window around the snapshot's mid price.
    if not s["bids"] or not s["asks"]:
        raise ConvertError("snapshot has an empty side")
    best_bid = max(Decimal(p) for p, _ in s["bids"])
    best_ask = min(Decimal(p) for p, _ in s["asks"])
    mid_ticks = int(((best_bid + best_ask) / 2 / tick).to_integral_value(ROUND_HALF_UP))
    min_price = mid_ticks - window
    num_levels = 2 * window
    if min_price < I32_MIN or min_price + num_levels > I32_MAX:
        raise ConvertError("prices do not fit in 32 bits at this tick size; use a larger --tick")

    def in_window(b):
        return min_price <= b < min_price + num_levels

    events = []
    last_ts = [0]

    def emit(ts, etype, ident, side, price, qty):
        ts = max(ts, last_ts[0])
        last_ts[0] = ts
        events.append(EVENT.pack(ts, ident, price, qty, etype, side))

    def emit_level(ts, side, change):
        if change is None:
            return
        b, total = change
        if not in_window(b):
            stats["dropped_out_of_window"] += 1
            return
        emit(ts, LEVEL_SET, 0, side, b, total)

    # --- synchronise the depth updates with the snapshot ---------------------
    # Order is the order of the file (the order the messages were received), never the
    # timestamps: update ids define the true sequence, and clocks can disagree slightly.
    depth = []
    trades = []
    for pos, m in enumerate(msgs):
        d = m["msg"].get("data", m["msg"])
        if d.get("e") == "depthUpdate":
            depth.append((pos, m["t"], d))
        elif d.get("e") == "aggTrade":
            trades.append((pos, m["t"], d))

    kept = []
    prev_u = None
    gap_pos = None  # file position of the first message after a gap; nothing from there on is used
    for pos, t, d in depth:
        U, u = int(d["U"]), int(d["u"])
        if prev_u is None:
            if u <= last_id:
                stats["skipped_old_updates"] += 1
                continue
            if not (U <= last_id + 1 <= u):
                raise ConvertError(
                    f"cannot synchronise: first usable update has U={U}, u={u} but snapshot lastUpdateId={last_id}. "
                    "Record again (the snapshot must arrive after the first websocket message).")
        else:
            if U != prev_u + 1:
                stats["gap"] = f"update ids jump from {prev_u} to {U}"
                gap_pos = pos
                break
        kept.append((pos, t, d))
        prev_u = u

    if not kept:
        raise ConvertError("no depth updates after the snapshot")
    first_pos, sync_t = kept[0][0], kept[0][1]
    end_pos = gap_pos if gap_pos is not None else len(msgs)

    # Snapshot first, stamped with the time of the first usable update.
    for p, q in s["bids"]:
        emit_level(sync_t, BUY, book.set_level(BUY, p, q))
        stats["snapshot_levels"] += 1
    for p, q in s["asks"]:
        emit_level(sync_t, SELL, book.set_level(SELL, p, q))
        stats["snapshot_levels"] += 1

    # Then updates and trades in the order they were received.
    timeline = [(pos, 0, t, d) for pos, t, d in kept]
    timeline += [(pos, 1, t, d) for pos, t, d in trades if first_pos <= pos < end_pos]
    timeline.sort(key=lambda x: x[0])
    for _, kind, t, d in timeline:
        if kind == 0:
            stats["depth_updates"] += 1
            for p, q in d["b"]:
                emit_level(t, BUY, book.set_level(BUY, p, q))
            for p, q in d["a"]:
                emit_level(t, SELL, book.set_level(SELL, p, q))
        else:
            price_ticks = int((Decimal(d["p"]) / tick).to_integral_value(ROUND_HALF_UP))
            if not in_window(price_ticks):
                stats["dropped_out_of_window"] += 1
                continue
            aggressor = SELL if d["m"] else BUY  # m = true means the buyer was the resting side
            emit(t, TRADE, int(d["a"]), aggressor, price_ticks, book.lots(d["q"]))
            stats["trades"] += 1

    header = HEADER.pack(MAGIC, VERSION, EVENT.size, len(events), min_price, num_levels,
                         2 * num_levels, 0, float(tick), float(qty_unit), 0)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(b"".join(events))

    stats["events_written"] = len(events)
    stats["window_ticks"] = (min_price, min_price + num_levels - 1)
    stats["clamped_quantities"] = book.clamped
    if meta:
        stats["symbol"] = meta.get("symbol")
    if not quiet:
        for k, v in stats.items():
            print(f"{k:24s} {v}", file=sys.stderr)
        if stats["gap"]:
            print("WARNING: stopped at a gap in the update sequence; later data was ignored.", file=sys.stderr)
        if stats["dropped_out_of_window"]:
            print("note: some prices fell outside the window; widen it with --window.", file=sys.stderr)
    return stats


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--tick", default="0.1", help="price bucket size in quote currency (default 0.1)")
    ap.add_argument("--qty-unit", default="0.00001", help="quantity lot size in base currency (default 0.00001)")
    ap.add_argument("--window", type=int, default=20000, help="ticks kept on each side of the opening mid price")
    args = ap.parse_args()
    try:
        convert(args.input, args.output, args.tick, args.qty_unit, args.window)
    except ConvertError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
