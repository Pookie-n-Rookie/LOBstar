"""Load and validate Binance futures daily files (bookTicker and aggTrades).

Prices become integer ticks and quantities integer lots, the same units the C++ engine
uses, so no floating point price ever reaches the research code.
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

import numpy as np
import pandas as pd

TICK = 0.1      # BTCUSDT perpetual price step
LOT = 0.001     # BTCUSDT perpetual quantity step


class DataError(ValueError):
    """The input violates a basic rule (order, crossed book, bad units)."""


@dataclass
class Quotes:
    """Best bid and ask changes. All arrays have the same length and are time sorted."""
    t_ms: np.ndarray      # int64, exchange transaction time, milliseconds
    bid_px: np.ndarray    # int64, ticks
    bid_qty: np.ndarray   # int64, lots
    ask_px: np.ndarray    # int64, ticks
    ask_qty: np.ndarray   # int64, lots
    dropped_rows: int = 0  # rows removed because a price or size was off the tick/lot grid

    def __len__(self) -> int:
        return len(self.t_ms)


@dataclass
class Trades:
    t_ms: np.ndarray      # int64 milliseconds
    px: np.ndarray        # int64 ticks
    qty: np.ndarray       # int64 lots
    sign: np.ndarray      # int8: +1 buyer was the aggressor, -1 seller was
    dropped_rows: int = 0  # rows removed because a price or size was off the tick/lot grid


def _to_units(values: np.ndarray, unit: float, what: str) -> np.ndarray:
    scaled = values / unit
    rounded = np.rint(scaled)
    if not np.all(np.abs(scaled - rounded) < 1e-4):
        raise DataError(f"{what}: values are not whole multiples of {unit}")
    return rounded.astype(np.int64)


def validate_quotes(q: Quotes) -> None:
    if len(q) == 0:
        raise DataError("no quotes")
    if np.any(np.diff(q.t_ms) < 0):
        raise DataError("quote timestamps go backwards")
    if np.any(q.bid_qty <= 0) or np.any(q.ask_qty <= 0):
        raise DataError("non-positive quote size")
    if np.any(q.bid_px >= q.ask_px):
        raise DataError("crossed or locked quote (bid >= ask)")


def validate_trades(tr: Trades) -> None:
    if len(tr.t_ms) and np.any(np.diff(tr.t_ms) < 0):
        raise DataError("trade timestamps go backwards")
    if np.any(tr.qty <= 0):
        raise DataError("non-positive trade size")


def _on_grid(values: np.ndarray, unit: float) -> np.ndarray:
    scaled = values / unit
    return np.abs(scaled - np.rint(scaled)) < 1e-4


def quotes_from_frame(df: pd.DataFrame) -> Quotes:
    """Convert a bookTicker frame. Rows whose price or size is off the grid are dropped and counted.

    Real files contain the odd malformed row (one ask of 26794.33 on a 0.1 tick market was
    found in a day of 11.4 million rows). Silently rounding it would invent a price, so it is
    removed and the count is reported on the result.
    """
    ok = (_on_grid(df["best_bid_price"].to_numpy(np.float64), TICK)
          & _on_grid(df["best_ask_price"].to_numpy(np.float64), TICK)
          & _on_grid(df["best_bid_qty"].to_numpy(np.float64), LOT)
          & _on_grid(df["best_ask_qty"].to_numpy(np.float64), LOT))
    dropped = int(len(ok) - ok.sum())
    if dropped:
        df = df[ok]
    q = Quotes(
        t_ms=df["transaction_time"].to_numpy(np.int64),
        bid_px=_to_units(df["best_bid_price"].to_numpy(np.float64), TICK, "bid price"),
        bid_qty=_to_units(df["best_bid_qty"].to_numpy(np.float64), LOT, "bid qty"),
        ask_px=_to_units(df["best_ask_price"].to_numpy(np.float64), TICK, "ask price"),
        ask_qty=_to_units(df["best_ask_qty"].to_numpy(np.float64), LOT, "ask qty"),
        dropped_rows=dropped,
    )
    validate_quotes(q)
    return q


def trades_from_frame(df: pd.DataFrame) -> Trades:
    ok = _on_grid(df["price"].to_numpy(np.float64), TICK) & _on_grid(df["quantity"].to_numpy(np.float64), LOT)
    dropped = int(len(ok) - ok.sum())
    if dropped:
        df = df[ok]
    # is_buyer_maker true means the buyer was resting, so the aggressor was a seller.
    maker = df["is_buyer_maker"].to_numpy()
    if maker.dtype != np.bool_:
        maker = np.array([str(v).lower() == "true" for v in maker])
    tr = Trades(
        t_ms=df["transact_time"].to_numpy(np.int64),
        px=_to_units(df["price"].to_numpy(np.float64), TICK, "trade price"),
        qty=_to_units(df["quantity"].to_numpy(np.float64), LOT, "trade qty"),
        sign=np.where(maker, -1, 1).astype(np.int8),
        dropped_rows=dropped,
    )
    validate_trades(tr)
    return tr


_QUOTE_COLS = ["best_bid_price", "best_bid_qty", "best_ask_price", "best_ask_qty", "transaction_time"]
_TRADE_COLS = ["price", "quantity", "transact_time", "is_buyer_maker"]


def read_quotes(path: Path, nrows: int | None = None) -> Quotes:
    return quotes_from_frame(pd.read_csv(path, usecols=_QUOTE_COLS, nrows=nrows))


def read_trades(path: Path) -> Trades:
    return trades_from_frame(pd.read_csv(path, usecols=_TRADE_COLS))


def load_day(symbol: str, day: str, raw_dir: Path, cache_dir: Path) -> tuple[Quotes, Trades]:
    """Read one day, using a compact .npz cache next to the raw zip files."""
    cache = cache_dir / f"{symbol}-{day}.npz"
    if cache.exists():
        z = np.load(cache)
        q = Quotes(z["q_t"], z["q_bp"], z["q_bq"], z["q_ap"], z["q_aq"], int(z["q_dropped"]))
        tr = Trades(z["t_t"], z["t_p"], z["t_q"], z["t_s"], int(z["t_dropped"]))
        return q, tr
    q = read_quotes(raw_dir / "bookTicker" / f"{symbol}-bookTicker-{day}.zip")
    tr = read_trades(raw_dir / "aggTrades" / f"{symbol}-aggTrades-{day}.zip")
    cache_dir.mkdir(parents=True, exist_ok=True)
    np.savez_compressed(cache, q_dropped=q.dropped_rows, t_dropped=tr.dropped_rows, q_t=q.t_ms, q_bp=q.bid_px, q_bq=q.bid_qty, q_ap=q.ask_px, q_aq=q.ask_qty,
                        t_t=tr.t_ms, t_p=tr.px, t_q=tr.qty, t_s=tr.sign)
    return q, tr
