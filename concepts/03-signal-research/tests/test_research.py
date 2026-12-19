"""Tests for the research code. Run:  python -I -m unittest discover -s concepts/03-signal-research/tests

Every check uses small inputs whose answers are worked out by hand, or synthetic data with a
planted relationship whose strength is known.
"""
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from lobstar_research import evaluate, features, fit, load  # noqa: E402
from lobstar_research.load import DataError, Quotes, Trades  # noqa: E402

DAY = features.DAY_MS


def quotes(rows):
    """rows: (t_ms, bid_px, bid_qty, ask_px, ask_qty)"""
    a = np.array(rows, dtype=np.int64)
    return Quotes(a[:, 0], a[:, 1], a[:, 2], a[:, 3], a[:, 4])


def trades(rows):
    """rows: (t_ms, px, qty, sign)"""
    if not rows:
        z = np.zeros(0, dtype=np.int64)
        return Trades(z, z, z, z.astype(np.int8))
    a = np.array(rows, dtype=np.int64)
    return Trades(a[:, 0], a[:, 1], a[:, 2], a[:, 3].astype(np.int8))


def random_day(seed, n=4000):
    rng = np.random.default_rng(seed)
    t = np.sort(rng.integers(0, 3_600_000, n))
    mid = 1000 + np.cumsum(rng.integers(-1, 2, n))
    bid = mid - 1
    ask = mid + 1 + rng.integers(0, 2, n)
    q = Quotes(t, bid.astype(np.int64), rng.integers(1, 500, n), ask.astype(np.int64), rng.integers(1, 500, n))
    m = 800
    tt = np.sort(rng.integers(0, 3_600_000, m))
    tr = Trades(tt, rng.integers(990, 1010, m), rng.integers(1, 50, m), rng.choice([-1, 1], m).astype(np.int8))
    return q, tr


class OfiTests(unittest.TestCase):
    def test_hand_computed_cases(self):
        # (t, bid_px, bid_qty, ask_px, ask_qty)
        q = quotes([
            (0, 100, 5, 102, 7),
            (1, 101, 5, 102, 7),    # bid price rises: +qb_n = +5 ; ask unchanged same qty: -7 + 7 -> total 5
            (2, 101, 8, 102, 7),    # bid qty 5 -> 8 at same price: +8 - 5 = +3
            (3, 101, 8, 102, 4),    # ask qty 7 -> 4: -4 + 7 = +3 (less selling pressure)
            (4, 100, 8, 102, 4),    # bid price falls: -qb_prev = -8
            (5, 100, 3, 101, 4),    # ask price falls to 101: -qa_n(4); bid qty 8->3: +3 - 8 = -5 ; total -9
        ])
        got = features.ofi_per_update(q)
        self.assertEqual(got.tolist(), [0, 5, 3, 3, -8, -9])

    def test_single_update_is_zero(self):
        self.assertEqual(features.ofi_per_update(quotes([(0, 1, 1, 2, 1)])).tolist(), [0.0])


class FormulaTests(unittest.TestCase):
    def test_imbalance_and_microprice(self):
        b, a = np.array([30]), np.array([10])
        self.assertAlmostEqual(features.imbalance(b, a)[0], 0.5)
        # bid 100, ask 102, sizes 30 / 10: (100*10 + 102*30)/40 = 101.5 ; mid = 101
        off = features.micro_offset(np.array([100]), np.array([102]), b, a)
        self.assertAlmostEqual(off[0], 0.5)

    def test_micro_offset_equals_half_spread_times_imbalance(self):
        rng = np.random.default_rng(3)
        bp = rng.integers(100, 200, 500)
        ap = bp + rng.integers(1, 6, 500)
        bq, aq = rng.integers(1, 99, 500), rng.integers(1, 99, 500)
        lhs = features.micro_offset(bp, ap, bq, aq)
        rhs = (ap - bp) / 2.0 * features.imbalance(bq, aq)
        np.testing.assert_allclose(lhs, rhs, atol=1e-9)


class FeatureSetTests(unittest.TestCase):
    def test_combined_model_leaves_out_the_redundant_feature(self):
        self.assertNotIn("micro_offset", features.COMBINED_NAMES)
        self.assertEqual(set(features.COMBINED_NAMES) | {"micro_offset"}, set(features.FEATURE_NAMES))

    def test_feature_matrix_columns_follow_the_names(self):
        q, tr = random_day(5, n=800)
        ds = features.build_day(q, tr, 1000, [1], window_steps=3)
        self.assertEqual(ds.X.shape[1], len(features.FEATURE_NAMES))
        i = features.FEATURE_NAMES.index("imbalance")
        k = ds.valid & (ds.mid > 0)
        qi = np.searchsorted(q.t_ms, ds.grid_ms[k], side="right") - 1
        np.testing.assert_allclose(ds.X[k, i], features.imbalance(q.bid_qty[qi], q.ask_qty[qi]), atol=1e-6)


class GridTests(unittest.TestCase):
    def setUp(self):
        # Quotes change at 0.5 s (mid 101) and 2.5 s (mid 103). Grid step is 1 s.
        self.q = quotes([(0, 100, 10, 102, 10), (500, 100, 20, 102, 10), (2500, 102, 10, 104, 10)])
        self.tr = trades([(700, 101, 4, 1), (1200, 101, 6, -1), (1800, 101, 3, 1)])
        self.ds = features.build_day(self.q, self.tr, 1000, [1, 2])

    def test_grid_uses_last_quote_at_or_before(self):
        # grid times 0,1000,2000,3000: mids 101,101,101,103
        self.assertEqual(self.ds.mid[:4].tolist(), [101.0, 101.0, 101.0, 103.0])

    def test_labels_look_forward_exactly(self):
        self.assertEqual(self.ds.labels[1][2], 2.0)    # mid(3000) - mid(2000)
        self.assertEqual(self.ds.labels[2][1], 2.0)    # mid(3000) - mid(1000)
        self.assertEqual(self.ds.labels[1][0], 0.0)

    def test_window_sums(self):
        flow = self.ds.X[:, features.FEATURE_NAMES.index("trade_flow")]
        # window (0,1000]: +4 ; (1000,2000]: -6 + 3 = -3
        self.assertEqual(flow[1], 4.0)
        self.assertEqual(flow[2], -3.0)
        ofi = self.ds.X[:, features.FEATURE_NAMES.index("ofi")]
        # update at 500 changes bid qty 10 -> 20: +20 - 10 = +10, falls in window (0,1000]
        self.assertEqual(ofi[1], 10.0)
        self.assertEqual(ofi[2], 0.0)

    def test_long_window_sums_cover_several_steps(self):
        ds = features.build_day(self.q, self.tr, 1000, [1], window_steps=2)
        col = features.FEATURE_NAMES.index
        # trade flow over (0, 2000]: +4 - 6 + 3 = +1 ; over (1000, 3000]: -6 + 3 = -3
        self.assertEqual(ds.X[2, col("trade_flow_w")], 1.0)
        self.assertEqual(ds.X[3, col("trade_flow_w")], -3.0)
        # ofi over (0, 2000] is the single +10 at 500 ms ; over (1000, 3000] it is the update at 2500
        self.assertEqual(ds.X[2, col("ofi_w")], 10.0)
        # mid change over the last 2 steps: mid(3000) - mid(1000) = 103 - 101
        self.assertEqual(ds.X[3, col("past_ret_w")], 2.0)
        # the first rows cannot have a full window, so they are marked unusable
        self.assertFalse(ds.valid[0] or ds.valid[1])
        self.assertTrue(ds.valid[2])

    def test_labels_unknown_at_end_of_day(self):
        self.assertTrue(np.isnan(self.ds.labels[2][-1]))
        self.assertTrue(np.isnan(self.ds.labels[1][-1]))


class NoLookaheadTests(unittest.TestCase):
    def test_changing_the_future_does_not_change_earlier_features(self):
        q, tr = random_day(1)
        T = 1_800_000
        base = features.build_day(q, tr, 1000, [5])

        q2 = Quotes(q.t_ms.copy(), q.bid_px.copy(), q.bid_qty.copy(), q.ask_px.copy(), q.ask_qty.copy())
        late = q2.t_ms > T
        q2.bid_px[late] += 7
        q2.ask_px[late] += 7
        q2.bid_qty[late] = 1
        q2.ask_qty[late] = 999
        tr2 = Trades(tr.t_ms.copy(), tr.px.copy(), tr.qty.copy(), tr.sign.copy())
        tr2.qty[tr2.t_ms > T] = 12345
        tr2.sign[tr2.t_ms > T] = 1
        alt = features.build_day(q2, tr2, 1000, [5])

        upto = base.grid_ms <= T
        np.testing.assert_array_equal(base.X[upto], alt.X[upto])
        np.testing.assert_array_equal(base.mid[upto], alt.mid[upto])
        # ...while the labels, which are allowed to look forward, do react near the boundary.
        self.assertFalse(np.array_equal(np.nan_to_num(base.labels[5]), np.nan_to_num(alt.labels[5])))


class FitTests(unittest.TestCase):
    def test_recovers_planted_coefficients(self):
        rng = np.random.default_rng(0)
        X = rng.normal(size=(20000, 3)) * [1, 10, 100]
        y = 0.5 * X[:, 0] - 0.02 * X[:, 1] + 0.003 * X[:, 2] + 1.0 + rng.normal(size=20000) * 0.1
        m = fit.fit_ols(X, y, ["a", "b", "c"])
        raw, icpt = m.raw_coefficients()
        np.testing.assert_allclose(raw, [0.5, -0.02, 0.003], rtol=0.02)
        self.assertAlmostEqual(icpt, 1.0, delta=0.02)
        np.testing.assert_allclose(m.predict(X[:50]), X[:50] @ raw + icpt, atol=1e-8)

    def test_pure_noise_has_no_out_of_sample_skill(self):
        rng = np.random.default_rng(1)
        Xtr, ytr = rng.normal(size=(5000, 4)), rng.normal(size=5000)
        Xte, yte = rng.normal(size=(5000, 4)), rng.normal(size=5000)
        m = fit.fit_ols(Xtr, ytr, list("abcd"))
        p = m.predict(Xte)
        self.assertLess(evaluate.r2_oos(yte, p, float(ytr.mean())), 0.001)   # not better than the mean
        self.assertLess(abs(evaluate.spearman(p, yte)), 0.05)

    def test_planted_signal_scores_well_out_of_sample(self):
        rng = np.random.default_rng(2)
        def make(n):
            X = rng.normal(size=(n, 2))
            return X, 0.8 * X[:, 0] + rng.normal(size=n)
        Xtr, ytr = make(8000)
        Xte, yte = make(8000)
        m = fit.fit_ols(Xtr, ytr, ["s", "n"])
        p = m.predict(Xte)
        # true correlation = 0.8/sqrt(0.64+1) = 0.62 ; R2 = 0.39
        self.assertAlmostEqual(np.corrcoef(p, yte)[0, 1], 0.62, delta=0.03)
        self.assertAlmostEqual(evaluate.r2_oos(yte, p, float(ytr.mean())), 0.39, delta=0.04)

    def test_nan_rows_are_dropped_in_training(self):
        X = np.array([[1.0], [2.0], [3.0], [4.0], [np.nan], [6.0]])
        y = np.array([2.0, 4.0, 6.0, 8.0, 100.0, np.nan])
        m = fit.fit_ols(X, y, ["x"])
        self.assertAlmostEqual(float(m.predict(np.array([[5.0]]))[0]), 10.0, places=6)


class SplitTests(unittest.TestCase):
    def test_order_and_gap(self):
        days = [f"2023-06-{d:02d}" for d in (5, 1, 3, 2, 4, 7, 6, 8, 9, 10)]
        tr, te = fit.split_days(days, 5, 1, 3)
        self.assertEqual(tr, ["2023-06-01", "2023-06-02", "2023-06-03", "2023-06-04", "2023-06-05"])
        self.assertEqual(te, ["2023-06-07", "2023-06-08", "2023-06-09"])    # 06-06 left out as the gap

    def test_not_enough_days(self):
        with self.assertRaises(ValueError):
            fit.split_days(["a", "b"], 2, 1, 1)


class MetricTests(unittest.TestCase):
    def test_spearman_with_ties(self):
        a = np.array([1, 2, 3, 4, 5.0])
        self.assertAlmostEqual(evaluate.spearman(a, a * 10), 1.0)
        self.assertAlmostEqual(evaluate.spearman(a, -a), -1.0)
        self.assertTrue(np.isnan(evaluate.spearman(a, np.ones(5))))

    def test_r2_uses_the_given_baseline(self):
        y = np.array([1.0, 2.0, 3.0])
        self.assertAlmostEqual(evaluate.r2_oos(y, y, 0.0), 1.0)
        # predicting the baseline exactly gives zero skill
        self.assertAlmostEqual(evaluate.r2_oos(y, np.full(3, 2.0), 2.0), 0.0)
        self.assertLess(evaluate.r2_oos(y, np.full(3, 5.0), 2.0), 0.0)

    def test_r2_baseline_differs_from_test_mean(self):
        # Test mean is 2 but the TRAIN mean (baseline) is 0. Predicting 0 is then exactly as good
        # as the baseline: zero skill. Measuring against the test mean would call it -6.
        y = np.array([1.0, 2.0, 3.0])
        self.assertAlmostEqual(evaluate.r2_oos(y, np.zeros(3), 0.0), 0.0)
        # Predicting the test mean beats a train baseline of 0: 1 - 2/14
        self.assertAlmostEqual(evaluate.r2_oos(y, np.full(3, 2.0), 0.0), 1 - 2 / 14)

    def test_hit_rate_ignores_flat_moves(self):
        y = np.array([1.0, -1.0, 0.0, 2.0, 0.0])
        p = np.array([0.5, 0.5, 0.5, -1.0, 0.0])
        # counted rows: 0 (hit), 1 (miss), 3 (miss)
        self.assertAlmostEqual(evaluate.hit_rate(y, p), 1 / 3)


class LoadTests(unittest.TestCase):
    def test_rejects_crossed_book(self):
        with self.assertRaises(DataError):
            load.validate_quotes(quotes([(0, 100, 1, 100, 1)]))

    def test_rejects_time_going_backwards(self):
        with self.assertRaises(DataError):
            load.validate_quotes(quotes([(5, 100, 1, 101, 1), (4, 100, 1, 101, 1)]))

    def test_rejects_zero_size(self):
        with self.assertRaises(DataError):
            load.validate_quotes(quotes([(0, 100, 0, 101, 1)]))

    def test_units(self):
        np.testing.assert_array_equal(load._to_units(np.array([27201.1, 27201.2]), load.TICK, "p"), [272011, 272012])
        with self.assertRaises(DataError):
            load._to_units(np.array([27201.15]), load.TICK, "p")

    def test_off_grid_row_is_dropped_and_counted(self):
        import pandas as pd
        qdf = pd.DataFrame({"best_bid_price": [100.0, 100.0, 100.1], "best_bid_qty": [1.0, 1.0, 1.0],
                            "best_ask_price": [100.1, 100.33, 100.2], "best_ask_qty": [1.0, 0.001, 2.0],
                            "transaction_time": [1, 2, 3]})
        q = load.quotes_from_frame(qdf)
        self.assertEqual(len(q), 2)
        self.assertEqual(q.dropped_rows, 1)
        self.assertEqual(q.t_ms.tolist(), [1, 3])

    def test_off_grid_trade_is_dropped_and_counted(self):
        import pandas as pd
        tdf = pd.DataFrame({"price": [100.0, 100.05, 100.1], "quantity": [1.0, 1.0, 0.0005],
                            "transact_time": [1, 2, 3], "is_buyer_maker": [True, True, False]})
        tr = load.trades_from_frame(tdf)
        self.assertEqual(len(tr.t_ms), 1)
        self.assertEqual(tr.dropped_rows, 2)

    def test_frames_to_arrays(self):
        import pandas as pd
        qdf = pd.DataFrame({"best_bid_price": [27201.1, 27201.1], "best_bid_qty": [12.0, 10.015],
                            "best_ask_price": [27201.2, 27201.2], "best_ask_qty": [3.77, 3.77],
                            "transaction_time": [1000, 1010]})
        q = load.quotes_from_frame(qdf)
        self.assertEqual(q.bid_qty.tolist(), [12000, 10015])
        tdf = pd.DataFrame({"price": [27201.1, 27201.2], "quantity": [0.43, 0.001],
                            "transact_time": [1000, 1010], "is_buyer_maker": [True, False]})
        tr = load.trades_from_frame(tdf)
        self.assertEqual(tr.sign.tolist(), [-1, 1])     # buyer-maker true -> seller aggressed
        self.assertEqual(tr.qty.tolist(), [430, 1])


if __name__ == "__main__":
    unittest.main()
