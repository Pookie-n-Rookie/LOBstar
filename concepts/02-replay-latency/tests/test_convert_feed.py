"""Tests for scripts/convert_feed.py, using a tiny hand-written recording with known answers."""

import json
import os
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "scripts"))
import convert_feed as cf  # noqa: E402

LEVEL_SET, TRADE = 5, 6
BUY, SELL = 0, 1


def depth(t, first, last, bids=(), asks=()):
    msg = {"stream": "btcusdt@depth@100ms",
           "data": {"e": "depthUpdate", "U": first, "u": last, "b": [list(x) for x in bids], "a": [list(x) for x in asks]}}
    return {"t": t, "src": "ws", "msg": msg}


def agg_trade(t, agg_id, price, qty, buyer_is_maker):
    return {"t": t, "src": "ws", "msg": {"stream": "btcusdt@aggTrade",
            "data": {"e": "aggTrade", "a": agg_id, "p": price, "q": qty, "m": buyer_is_maker}}}


def snapshot(t, last_id, bids, asks):
    return {"t": t, "src": "snapshot", "msg": {"lastUpdateId": last_id, "bids": [list(x) for x in bids],
                                               "asks": [list(x) for x in asks]}}


def write_jsonl(path, objs):
    with open(path, "w") as f:
        f.write(json.dumps({"meta": {"symbol": "BTCUSDT"}}) + "\n")
        for o in objs:
            f.write(json.dumps(o) + "\n")


def read_lobev(path):
    with open(path, "rb") as f:
        data = f.read()
    hdr = cf.HEADER.unpack(data[:64])
    events = [cf.EVENT.unpack(data[64 + i * 32: 96 + i * 32]) for i in range(hdr[3])]
    assert len(data) == 64 + hdr[3] * 32
    return hdr, events  # event = (ts, id, price, qty, type, side)


class ConvertTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.inp = os.path.join(self.dir.name, "in.jsonl")
        self.out = os.path.join(self.dir.name, "out.lobev")

    def tearDown(self):
        self.dir.cleanup()

    def convert(self, objs, **kw):
        write_jsonl(self.inp, objs)
        kw.setdefault("quiet", True)
        kw.setdefault("window", 50)
        stats = cf.convert(self.inp, self.out, "0.1", "0.00001", **kw)
        hdr, events = read_lobev(self.out)
        return stats, hdr, events

    def standard(self):
        return [
            depth(1000, 90, 99, bids=[("99.00", "9")]),                                   # older than the snapshot: skipped
            depth(2000, 100, 101, bids=[("99.95", "0")], asks=[("100.05", "2.0")]),
            agg_trade(2500, 777, "100.10", "0.5", True),                                  # buyer is maker: seller aggressed
            depth(3000, 102, 103, bids=[("99.80", "5.0")]),
            snapshot(3500, 100, bids=[("99.95", "1.0"), ("99.90", "2.0")], asks=[("100.05", "1.5")]),
        ]

    def test_known_answer(self):
        stats, hdr, ev = self.convert(self.standard())
        # mid = 100.00 -> 1000 ticks; window 50 -> prices 950..1049
        self.assertEqual(hdr[0], b"LOBEV001")
        self.assertEqual((hdr[1], hdr[2]), (1, 32))
        self.assertEqual((hdr[4], hdr[5]), (950, 100))   # min_price, num_levels
        self.assertEqual(hdr[3], len(ev))
        self.assertAlmostEqual(hdr[8], 0.1)
        self.assertEqual(stats["skipped_old_updates"], 1)
        self.assertIsNone(stats["gap"])

        lots = lambda x: int(round(x * 100000))
        expected = [
            # snapshot, stamped with the time of the first usable update (2000)
            (2000, 0, 999, lots(1.0), LEVEL_SET, BUY),    # 99.95 -> bucket 999 (rounds down)
            (2000, 0, 999, lots(3.0), LEVEL_SET, BUY),    # 99.90 -> same bucket, total 3.0
            (2000, 0, 1001, lots(1.5), LEVEL_SET, SELL),  # 100.05 -> bucket 1001 (rounds up)
            # update 100..101
            (2000, 0, 999, lots(2.0), LEVEL_SET, BUY),    # 99.95 removed: bucket total 2.0
            (2000, 0, 1001, lots(2.0), LEVEL_SET, SELL),  # ask 100.05 now 2.0
            (2500, 777, 1001, lots(0.5), TRADE, SELL),    # trade at 100.10
            # update 102..103
            (3000, 0, 998, lots(5.0), LEVEL_SET, BUY),    # 99.80 -> bucket 998
        ]
        self.assertEqual(ev, expected)

    def test_bids_round_down_asks_round_up_so_book_never_crosses(self):
        objs = [depth(2000, 100, 101), snapshot(3000, 100, bids=[("99.99", "1")], asks=[("100.01", "1")])]
        _, _, ev = self.convert(objs)
        bid = [e for e in ev if e[5] == BUY][0][2]
        ask = [e for e in ev if e[5] == SELL][0][2]
        self.assertEqual((bid, ask), (999, 1001))
        self.assertLess(bid, ask)

    def test_timestamps_never_go_backwards(self):
        objs = self.standard()
        objs[1]["t"] = 1500  # an out-of-order receive time
        objs[3]["t"] = 1400
        _, _, ev = self.convert(objs)
        ts = [e[0] for e in ev]
        self.assertEqual(ts, sorted(ts))

    def test_stops_at_a_gap_and_says_so(self):
        objs = self.standard()
        objs.insert(4, depth(3200, 110, 111, bids=[("99.70", "1.0")]))   # should have started at 104
        stats, _, ev = self.convert(objs)
        self.assertIn("jump", stats["gap"])
        self.assertEqual(ev[-1][2], 998)                                 # last event is from before the gap
        self.assertFalse(any(e[2] == 997 for e in ev))                   # 99.70 -> 997 never applied

    def test_refuses_when_it_cannot_synchronise(self):
        objs = [depth(2000, 120, 125, bids=[("99.80", "1")]), snapshot(3000, 100, [("99.95", "1")], [("100.05", "1")])]
        write_jsonl(self.inp, objs)
        with self.assertRaises(cf.ConvertError):
            cf.convert(self.inp, self.out, "0.1", "0.00001", 50, quiet=True)

    def test_refuses_without_a_snapshot(self):
        write_jsonl(self.inp, [depth(2000, 100, 101)])
        with self.assertRaises(cf.ConvertError):
            cf.convert(self.inp, self.out, "0.1", "0.00001", 50, quiet=True)

    def test_prices_outside_the_window_are_dropped_and_counted(self):
        objs = [depth(2000, 100, 101, bids=[("50.00", "1")]),            # 500 ticks: outside 950..1049
                agg_trade(2100, 5, "200.00", "1", False),                # 2000 ticks: outside
                snapshot(3000, 100, [("99.95", "1")], [("100.05", "1")])]
        stats, _, ev = self.convert(objs)
        self.assertEqual(stats["dropped_out_of_window"], 2)
        self.assertEqual(stats["trades"], 0)
        self.assertTrue(all(950 <= e[2] < 1050 for e in ev))

    def test_buyer_aggressor_when_seller_is_maker(self):
        objs = [depth(2000, 100, 101), agg_trade(2100, 9, "100.00", "1", False),
                snapshot(3000, 100, [("99.95", "1")], [("100.05", "1")])]
        _, _, ev = self.convert(objs)
        trade = [e for e in ev if e[4] == TRADE][0]
        self.assertEqual(trade[5], BUY)

    def test_zero_quantity_for_unknown_level_is_ignored(self):
        objs = [depth(2000, 100, 101, bids=[("90.00", "0")]),
                snapshot(3000, 100, [("99.95", "1")], [("100.05", "1")])]
        _, _, ev = self.convert(objs)
        self.assertEqual(len(ev), 2)  # just the two snapshot levels


if __name__ == "__main__":
    unittest.main(verbosity=1)
