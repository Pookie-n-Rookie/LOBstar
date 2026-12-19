"""Features and labels on a regular time grid.

Rule for every function here: the value at grid time g may use data with timestamp <= g
and nothing later. Labels are the only thing that look forward, and they are kept in
separate arrays so a feature can never pick them up by accident.
"""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np

from .load import Quotes, Trades

DAY_MS = 86_400_000
# "_w" features cover a longer trailing window (window_steps grid steps) than the one-step ones.
FEATURE_NAMES = ["ofi", "imbalance", "micro_offset", "trade_flow", "past_ret", "ofi_w", "trade_flow_w", "past_ret_w"]
# micro_offset is not in the combined model: it equals (spread / 2) * imbalance exactly (tested),
# and the spread is almost always one tick, so it adds nothing but collinearity.
COMBINED_NAMES = [n for n in FEATURE_NAMES if n != "micro_offset"]


def ofi_per_update(q: Quotes) -> np.ndarray:
    """Order flow imbalance of each quote update (Cont, Kukanov and Stoikov, 2014).

    e_n = [Pb_n >= Pb_{n-1}] * qb_n - [Pb_n <= Pb_{n-1}] * qb_{n-1}
        - [Pa_n <= Pa_{n-1}] * qa_n + [Pa_n >= Pa_{n-1}] * qa_{n-1}

    Positive means buying pressure. The first update has no predecessor and gets 0.
    """
    e = np.zeros(len(q), dtype=np.float64)
    if len(q) < 2:
        return e
    pb, pb0 = q.bid_px[1:], q.bid_px[:-1]
    pa, pa0 = q.ask_px[1:], q.ask_px[:-1]
    qb, qb0 = q.bid_qty[1:], q.bid_qty[:-1]
    qa, qa0 = q.ask_qty[1:], q.ask_qty[:-1]
    e[1:] = (np.where(pb >= pb0, qb, 0) - np.where(pb <= pb0, qb0, 0)
             - np.where(pa <= pa0, qa, 0) + np.where(pa >= pa0, qa0, 0))
    return e


def imbalance(bid_qty: np.ndarray, ask_qty: np.ndarray) -> np.ndarray:
    """(bid - ask) / (bid + ask), in [-1, +1]."""
    b, a = bid_qty.astype(np.float64), ask_qty.astype(np.float64)
    return (b - a) / (b + a)


def micro_offset(bid_px, ask_px, bid_qty, ask_qty) -> np.ndarray:
    """Microprice minus mid, in ticks.

    microprice = (bid * ask_qty + ask * bid_qty) / (bid_qty + ask_qty). It leans toward the
    side with less size, because that side is more likely to be consumed first.
    """
    bp, ap = bid_px.astype(np.float64), ask_px.astype(np.float64)
    b, a = bid_qty.astype(np.float64), ask_qty.astype(np.float64)
    return (bp * a + ap * b) / (b + a) - (bp + ap) / 2.0


@dataclass
class Dataset:
    """One day on a regular grid. Row k describes grid time grid_ms[k]."""
    grid_ms: np.ndarray
    X: np.ndarray                 # (rows, features), no lookahead
    spread: np.ndarray            # ticks at grid time
    mid: np.ndarray               # ticks at grid time (float)
    labels: dict[int, np.ndarray]  # horizon in grid steps -> mid change in ticks, NaN if unknown
    valid: np.ndarray             # rows where every feature is defined


def _last_index_at_or_before(times: np.ndarray, grid: np.ndarray) -> np.ndarray:
    return np.searchsorted(times, grid, side="right") - 1


def _trailing(a: np.ndarray, k: int) -> np.ndarray:
    """a[i] - a[i-k] for a running total a; the first k rows are not meaningful (marked invalid)."""
    out = np.zeros_like(a)
    out[k:] = a[k:] - a[:-k]
    return out


def build_day(q: Quotes, tr: Trades, step_ms: int, horizons: list[int], window_steps: int = 10) -> Dataset:
    """Sample one day at a regular grid and build features and forward labels.

    step_ms       grid spacing (e.g. 100 for a tenth of a second)
    horizons      label horizons in grid steps (5 means mid(t + 5 steps) - mid(t))
    window_steps  length of the longer trailing window used by the "_w" features
    """
    day0 = (int(q.t_ms[0]) // DAY_MS) * DAY_MS
    grid = np.arange(day0, day0 + DAY_MS + 1, step_ms, dtype=np.int64)

    qi = _last_index_at_or_before(q.t_ms, grid)           # quote in force at each grid time
    have = qi >= 0
    qi_c = np.clip(qi, 0, None)

    mid = (q.bid_px[qi_c] + q.ask_px[qi_c]) / 2.0
    spread = (q.ask_px[qi_c] - q.bid_px[qi_c]).astype(np.float64)

    # Sums over the window (previous grid time, this grid time]: difference of running totals.
    ofi_cum = np.concatenate([[0.0], np.cumsum(ofi_per_update(q))])        # ofi_cum[i+1] = sum up to update i
    ofi_at = ofi_cum[qi_c + 1] * have
    ofi = _trailing(ofi_at, 1)
    ofi_w = _trailing(ofi_at, window_steps)

    ti = _last_index_at_or_before(tr.t_ms, grid)
    signed = np.concatenate([[0.0], np.cumsum(tr.sign.astype(np.float64) * tr.qty)])
    flow_at = signed[ti + 1]
    trade_flow = _trailing(flow_at, 1)
    trade_flow_w = _trailing(flow_at, window_steps)

    past_ret = _trailing(mid, 1)
    past_ret_w = _trailing(mid, window_steps)

    X = np.column_stack([
        ofi,
        imbalance(q.bid_qty[qi_c], q.ask_qty[qi_c]),
        micro_offset(q.bid_px[qi_c], q.ask_px[qi_c], q.bid_qty[qi_c], q.ask_qty[qi_c]),
        trade_flow,
        past_ret,
        ofi_w,
        trade_flow_w,
        past_ret_w,
    ])

    valid = have.copy()
    valid[:window_steps] = False             # the longest trailing window needs a full history
    # A quote must also have existed at the start of the longest window, so the window is real.
    valid[window_steps:] &= have[:-window_steps]

    labels = {}
    for h in horizons:
        y = np.full(len(grid), np.nan)
        change = mid[h:] - mid[:-h]
        known = have[h:] & have[:-h]          # a quote existed at both ends
        y[:-h] = np.where(known, change, np.nan)
        labels[h] = y
    # float32 halves the memory (a 100 ms grid over many days is large). Every value here is a
    # small whole or half number or a ratio, so float32 loses nothing that matters; the label
    # differences were computed in float64 before this cast.
    return Dataset(grid, X.astype(np.float32), spread.astype(np.float32), mid.astype(np.float32),
                   {h: y.astype(np.float32) for h, y in labels.items()}, valid)
