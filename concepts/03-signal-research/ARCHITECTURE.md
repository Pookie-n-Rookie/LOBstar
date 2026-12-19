# 03 Signal Research: Architecture

**Job:** test, with honest statistics, whether the shape of the order book predicts
short-term price moves, and by how much.

Status: planned. Nothing here is implemented yet. This part is Python and runs offline.

## 1. Pipeline

```mermaid
flowchart TB
    LOG[(Feature log<br/>written by the engine)] --> LOAD[Load and validate<br/>sorted, no gaps, no duplicates]
    LOAD --> LAB[Build labels<br/>future mid-price change at horizon h]
    LOAD --> FEA[Features<br/>imbalance, microprice offset, OFI, trade sign]
    LAB --> SPL[Time split<br/>train earlier, test later, gap between]
    FEA --> SPL
    SPL --> FIT[Fit on train<br/>ordinary least squares]
    FIT --> EVA[Evaluate on test<br/>R2, information coefficient, hit rate]
    EVA --> HOR[Repeat for several horizons<br/>how fast does the signal decay]
    HOR --> PLT[Plots and tables]
    PLT --> NOTE[Short written finding<br/>including negative results]
    FIT --> PAR[Signal parameters<br/>exported for the strategy]
```

## 2. Definitions

```
mid           = (best_bid + best_ask) / 2
imbalance     = (bid_qty - ask_qty) / (bid_qty + ask_qty)         in [-1, +1]
microprice    = (bid * ask_qty + ask * bid_qty) / (bid_qty + ask_qty)
OFI (per event, top of book)
              = change in bid size at best bid  (if bid price did not fall)
              - change in ask size at best ask  (if ask price did not rise)
              (plus the standard cases when the best price itself moves)
label(t, h)   = mid(t + h) - mid(t)
model         = label = a + b1 * OFI + b2 * imbalance + b3 * (microprice - mid) + noise
fit           : b = (X'X)^-1 X'y
IC            = rank correlation between prediction and realised label
```

## 3. Rules that keep the result valid

- **No lookahead:** a feature at time t uses only data up to t.
- **Time-ordered split:** never shuffle. Train on the earlier period, test on the later.
- **Gap between train and test** at least as long as the label horizon, so overlapping
  labels do not leak.
- **Report only test-period numbers.** Anything tuned on train is labelled as such.
- **Check stability:** repeat across different days and show the spread.
- **Costs matter:** compare predicted move in ticks with the spread and fees. A
  statistically real signal can still be worthless after costs.
- **Negative results are written up as such.**

## 4. Hand-off to the strategy

```mermaid
flowchart LR
    FIT[Fitted coefficients] --> JSON[signal.json<br/>coefficients, horizon, scaling]
    JSON --> CFG[Strategy config<br/>read by the C++ market maker]
```

The C++ side only evaluates a linear formula with fixed coefficients. No Python runs
inside the backtest.

## 5. Planned files

```
src/load.py            read and validate the engine's feature log
src/features.py        feature definitions (mirror the C++ ones, tested for equality)
src/labels.py          forward returns with the time-gap rule
src/fit.py             OLS and time split
src/evaluate.py        R2, IC, decay by horizon, stability
notebooks/             exploration and the final plots
requirements.txt       numpy, pandas, matplotlib, statsmodels
```

A test checks that the Python features equal the C++ features on the same input, so the
research and the engine cannot silently disagree.

## 6. Output (not claimed yet)

Predictive power by horizon on held-out data, signal decay, and a one-page finding.
