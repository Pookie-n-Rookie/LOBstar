#!/usr/bin/env python3
"""Record Binance public market data (depth updates and trades) to a JSON-lines file.

No account, API key or money is involved: these are public streams.

    pip install websockets
    python scripts/record_feed.py --symbol BTCUSDT --seconds 300 --out data/btcusdt.jsonl

Venues:
    --venue us   Binance.US   (default)
    --venue com  Binance.com  (blocked in some countries)

What is written, one JSON object per line:
    {"meta": {...}}                                  first line: what and when
    {"t": <local ns>, "src": "ws", "msg": {...}}     every websocket message, as received
    {"t": <local ns>, "src": "snapshot", "msg": {...}}   one REST order book snapshot

The snapshot is fetched after the first websocket message arrives, so the recording
contains every update needed to build a consistent book from the snapshot onward
(Binance's documented procedure). scripts/convert_feed.py does that synchronisation
offline and writes the binary event file the C++ replay engine reads.

A dropped connection ends the recording: a gap in the update sequence would make the
rest unusable anyway.
"""

import argparse
import asyncio
import json
import sys
import time
import urllib.request

VENUES = {
    "us": ("https://api.binance.us", "wss://stream.binance.us:9443"),
    "com": ("https://api.binance.com", "wss://stream.binance.com:9443"),
}


def fetch_snapshot(rest_base: str, symbol: str, limit: int) -> dict:
    url = f"{rest_base}/api/v3/depth?symbol={symbol.upper()}&limit={limit}"
    with urllib.request.urlopen(url, timeout=15) as resp:
        return json.loads(resp.read())


async def record(args) -> int:
    try:
        import websockets
    except ImportError:
        print("error: install the websockets package first:  pip install websockets", file=sys.stderr)
        return 2

    rest_base, ws_base = VENUES[args.venue]
    sym = args.symbol.lower()
    url = f"{ws_base}/stream?streams={sym}@depth@100ms/{sym}@aggTrade"

    n_ws = 0
    snapshot_task = None
    snapshot_written = False
    started = time.time_ns()

    with open(args.out, "w", encoding="utf-8", buffering=1) as out:
        meta = {"venue": args.venue, "symbol": args.symbol.upper(), "started_ns": started,
                "seconds": args.seconds, "depth_limit": args.depth}
        out.write(json.dumps({"meta": meta}) + "\n")

        async with websockets.connect(url, max_size=None, ping_interval=20, ping_timeout=20) as ws:
            deadline = time.monotonic() + args.seconds
            while time.monotonic() < deadline:
                try:
                    raw = await asyncio.wait_for(ws.recv(), timeout=10)
                except asyncio.TimeoutError:
                    print("warning: no message for 10 s", file=sys.stderr)
                    continue
                t = time.time_ns()
                # The raw message is already JSON, so splice it in without re-encoding.
                out.write('{"t":%d,"src":"ws","msg":%s}\n' % (t, raw))
                n_ws += 1

                if snapshot_task is None:
                    snapshot_task = asyncio.create_task(
                        asyncio.to_thread(fetch_snapshot, rest_base, args.symbol, args.depth))
                if snapshot_task.done() and not snapshot_written:
                    snap = snapshot_task.result()
                    out.write(json.dumps({"t": time.time_ns(), "src": "snapshot", "msg": snap}) + "\n")
                    snapshot_written = True
                if n_ws % 200 == 0:
                    print(f"\r{n_ws} messages, {int(deadline - time.monotonic())} s left", end="", file=sys.stderr)

        if snapshot_task is not None and not snapshot_written:
            snap = await snapshot_task
            out.write(json.dumps({"t": time.time_ns(), "src": "snapshot", "msg": snap}) + "\n")
            snapshot_written = True

    print(f"\nrecorded {n_ws} websocket messages + snapshot={snapshot_written} -> {args.out}", file=sys.stderr)
    return 0 if snapshot_written and n_ws > 0 else 1


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--symbol", default="BTCUSDT")
    ap.add_argument("--venue", choices=sorted(VENUES), default="us")
    ap.add_argument("--seconds", type=int, default=60)
    ap.add_argument("--depth", type=int, default=1000, help="snapshot depth (max 1000, or 5000 on some venues)")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    try:
        return asyncio.run(record(args))
    except KeyboardInterrupt:
        print("\nstopped", file=sys.stderr)
        return 130


if __name__ == "__main__":
    sys.exit(main())
