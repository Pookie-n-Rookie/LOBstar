"""Tests for scripts/convert_bookticker.py. Run with the project venv:
    python -I -m unittest discover -s concepts/04-market-making/tests
"""
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT / "concepts" / "03-signal-research" / "src"))

import convert_bookticker as cb  # noqa: E402
from lobstar_research.load import Quotes, Trades  # noqa: E402


def random_market(seed, n=300, m=120):
    rng = np.random.default_rng(seed)
    t = np.sort(rng.integers(1000, 1100, n))              # many rows share a millisecond
    mid = 1000 + np.cumsum(rng.integers(-2, 3, n))
    bid = mid - rng.integers(1, 3, n)
    ask = mid + rng.integers(1, 3, n)
    q = Quotes(t, bid.astype(np.int64), rng.integers(1, 50, n), ask.astype(np.int64), rng.integers(1, 50, n))
    tt = np.sort(rng.integers(1000, 1100, m))
    tr = Trades(tt, rng.integers(990, 1010, m), rng.integers(1, 9, m), rng.choice([-1, 1], m).astype(np.int8))
    return q, tr


def write_and_read(q, tr, chunk):
    old = cb.CHUNK_ROWS
    cb.CHUNK_ROWS = chunk
    try:
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.lobev"
            total, _ = cb.convert(q, tr, p)
            raw = p.read_bytes()
    finally:
        cb.CHUNK_ROWS = old
    header, body = raw[:64], raw[64:]
    ev = np.frombuffer(body, dtype=cb.EVENT_DTYPE)
    assert len(ev) == total
    return header, ev


class ConverterTests(unittest.TestCase):
    def test_chunked_output_equals_single_chunk(self):
        q, tr = random_market(1)
        h1, e1 = write_and_read(q, tr, 10_000)
        for chunk in (1, 7, 64):
            h2, e2 = write_and_read(q, tr, chunk)
            self.assertEqual(h1, h2)
            np.testing.assert_array_equal(e1, e2)

    def test_time_is_nondecreasing_and_trades_come_first_at_equal_time(self):
        q, tr = random_market(2)
        _, ev = write_and_read(q, tr, 50)
        ts = ev["ts"].astype(np.int64)
        self.assertTrue(np.all(np.diff(ts) >= 0))
        # whenever a trade and a quote event share a timestamp, no quote event precedes the trade
        for t in np.unique(ts):
            kinds = ev["type"][ts == t]
            first_quote = np.argmax(kinds == cb.LEVEL_SET) if (kinds == cb.LEVEL_SET).any() else len(kinds)
            self.assertFalse((kinds[first_quote:] == cb.TRADE).any(), f"trade after quote at ts {t}")

    def test_every_event_count_and_marks(self):
        q, tr = random_market(3)
        _, ev = write_and_read(q, tr, 40)
        self.assertEqual(int((ev["type"] == cb.TRADE).sum()), len(tr.t_ms))
        marks = ev["id"][ev["id"] != 0]
        np.testing.assert_array_equal(marks, np.arange(1, len(q) + 1))      # one mark per quote row, in order

    def test_book_is_never_crossed_and_ends_each_row_at_the_quote(self):
        q, tr = random_market(4, n=2000, m=0)
        _, ev = write_and_read(q, None if len(tr.t_ms) == 0 else None, 128)
        bids, asks = {}, {}
        for e in ev:
            book = bids if e["side"] == cb.BUY else asks
            if e["qty"] == 0:
                book.pop(int(e["price"]), None)
            else:
                book[int(e["price"])] = int(e["qty"])
            if bids and asks:
                self.assertLess(max(bids), min(asks), "book crossed in the middle of an update")
            if e["id"]:
                row = int(e["id"]) - 1
                self.assertEqual((max(bids), bids[max(bids)]), (int(q.bid_px[row]), int(q.bid_qty[row])))
                self.assertEqual((min(asks), asks[min(asks)]), (int(q.ask_px[row]), int(q.ask_qty[row])))
                self.assertEqual((len(bids), len(asks)), (1, 1))

    def test_trade_side_is_the_aggressor(self):
        q = Quotes(np.array([5]), np.array([100]), np.array([1]), np.array([101]), np.array([1]))
        tr = Trades(np.array([5]), np.array([100]), np.array([3]), np.array([-1], dtype=np.int8))   # seller aggressed
        _, ev = write_and_read(q, tr, 10)
        t = ev[ev["type"] == cb.TRADE][0]
        self.assertEqual((int(t["side"]), int(t["price"]), int(t["qty"])), (cb.SELL, 100, 3))

    def test_header_describes_the_window(self):
        q, tr = random_market(5)
        h, ev = write_and_read(q, tr, 50)
        magic, version, size, count, min_price, num_levels, max_orders, _, tick, lot, _ = cb.HEADER.unpack(h)
        self.assertEqual((magic, version, size, count), (b"LOBEV001", 1, 32, len(ev)))
        self.assertLessEqual(min_price, int(min(q.bid_px.min(), q.ask_px.min())))
        self.assertGreaterEqual(min_price + num_levels - 1, int(max(q.bid_px.max(), q.ask_px.max())))


if __name__ == "__main__":
    unittest.main()
