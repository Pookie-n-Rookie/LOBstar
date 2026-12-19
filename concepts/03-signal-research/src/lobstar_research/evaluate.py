"""Out-of-sample scores. Everything here is computed on data the model never saw."""
from __future__ import annotations

import numpy as np
import pandas as pd


def spearman(a: np.ndarray, b: np.ndarray) -> float:
    """Rank correlation (information coefficient). Ties get average ranks."""
    if len(a) < 3:
        return float("nan")
    ra = pd.Series(a).rank(method="average").to_numpy()
    rb = pd.Series(b).rank(method="average").to_numpy()
    if ra.std() == 0 or rb.std() == 0:
        return float("nan")
    return float(np.corrcoef(ra, rb)[0, 1])


def r2_oos(y: np.ndarray, pred: np.ndarray, baseline: float) -> float:
    """1 - SSE(model) / SSE(constant baseline). Baseline is the TRAIN mean, not the test mean.

    Positive means the model beats always predicting the training average. Negative means it
    is worse than that (it can be negative, which is the honest outcome for a useless signal).
    """
    sse = float(np.sum((y - pred) ** 2))
    sst = float(np.sum((y - baseline) ** 2))
    return 1.0 - sse / sst if sst > 0 else float("nan")


def hit_rate(y: np.ndarray, pred: np.ndarray) -> float:
    """Share of rows where the sign of the prediction matches the sign of the move.

    Only rows where the price actually moved are counted (most rows have no move at all).
    """
    m = (y != 0) & (pred != 0)
    return float(np.mean(np.sign(y[m]) == np.sign(pred[m]))) if m.any() else float("nan")


def score(y: np.ndarray, pred: np.ndarray, baseline: float, spread: np.ndarray) -> dict:
    """All headline numbers for one set of rows."""
    return {
        "rows": int(len(y)),
        "ic": spearman(pred, y),
        "r2": r2_oos(y, pred, baseline),
        "hit_rate": hit_rate(y, pred),
        "mean_abs_pred_ticks": float(np.mean(np.abs(pred))),
        "mean_half_spread_ticks": float(np.mean(spread) / 2.0),
        # Fraction of rows where the predicted move is larger than the cost of crossing half the spread.
        "share_pred_beats_half_spread": float(np.mean(np.abs(pred) > spread / 2.0)),
    }


def usable(X: np.ndarray, y: np.ndarray, valid: np.ndarray) -> np.ndarray:
    return valid & np.isfinite(y) & np.all(np.isfinite(X), axis=1)
