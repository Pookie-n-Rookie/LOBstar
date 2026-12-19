"""Ordinary least squares with train-only standardisation, and the time split rule."""
from __future__ import annotations

from dataclasses import dataclass

import numpy as np


def split_days(days: list[str], n_train: int, gap_days: int, n_test: int) -> tuple[list[str], list[str]]:
    """Time-ordered split: train first, then a gap, then test. Never shuffled.

    The gap is whole days, far longer than any label horizon, so a label that looks
    forward from the last training row cannot overlap the first test row.
    """
    need = n_train + gap_days + n_test
    if len(days) < need:
        raise ValueError(f"need {need} days, have {len(days)}")
    ordered = sorted(days)
    return ordered[:n_train], ordered[n_train + gap_days: n_train + gap_days + n_test]


@dataclass
class LinearModel:
    names: list[str]
    mean: np.ndarray       # training feature means
    scale: np.ndarray      # training feature standard deviations
    coef_std: np.ndarray   # coefficients on standardised features
    intercept_std: float

    def predict(self, X: np.ndarray) -> np.ndarray:
        return ((X - self.mean) / self.scale) @ self.coef_std + self.intercept_std

    def raw_coefficients(self) -> tuple[np.ndarray, float]:
        """Coefficients and intercept on the original feature units."""
        b = self.coef_std / self.scale
        return b, float(self.intercept_std - np.sum(b * self.mean))


def fit_ols(X: np.ndarray, y: np.ndarray, names: list[str]) -> LinearModel:
    """Least squares y ~ X using training rows only. Rows with NaN are dropped."""
    ok = np.isfinite(y) & np.all(np.isfinite(X), axis=1)
    X, y = X[ok], y[ok]
    if len(y) < len(names) + 2:
        raise ValueError("not enough training rows")
    mean = X.mean(axis=0)
    scale = X.std(axis=0)
    scale = np.where(scale > 0, scale, 1.0)
    Z = (X - mean) / scale
    A = np.column_stack([Z, np.ones(len(Z))])
    beta, *_ = np.linalg.lstsq(A, y, rcond=None)
    return LinearModel(list(names), mean, scale, beta[:-1], float(beta[-1]))
