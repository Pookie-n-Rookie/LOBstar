# 03 Signal Research: Architecture

[← System overview](../../docs/ARCHITECTURE.md)

**Job:** test, with honest statistics, whether the shape of the order book predicts
short-term price moves, and by how much. Python, offline, never on the hot path.

**In plain words:** it asks one question on real data: when the book is lopsided, does the price tend to move that way next? The answer is yes, a little (rank correlation 0.38 on days never used for fitting), and far too little to pay trading fees on its own.

Status: **implemented, tested and run on real data** (9 days of BTCUSDT futures). The
features are checked against the C++ engine. The result is a measured finding, written up in
[findings/FINDINGS.md](findings/FINDINGS.md). Not built: richer multi-level depth features
(the public history has only the best bid and ask), and a live-trading hand-off.

## 1. Pipeline

```mermaid
flowchart TB
    FETCH[fetch_binance.py<br/>download + checksum] --> RAW[(data/raw<br/>bookTicker + aggTrades zips)]
    RAW --> LOAD[load.py<br/>ticks and lots, validate,<br/>drop and count malformed rows]
    LOAD --> CACHE[(data/cache<br/>compact .npz per day)]
    CACHE --> GRID[features.py<br/>100 ms grid, last quote at or before t]
    GRID --> FEA[Features at t<br/>imbalance, OFI, trade flow,<br/>past move, microprice]
    GRID --> LAB[Labels<br/>mid change over h seconds ahead]
    FEA --> SPL[fit.py<br/>train days, gap day, test days]
    LAB --> SPL
    SPL --> FIT[Fit on train only<br/>least squares]
    FIT --> EVA[evaluate.py<br/>IC, R2, hit rate, per test day]
    EVA --> OUT[findings/<br/>results.json, plots, signal.json]
    FIT --> OUT
    RAW -. first rows .-> CONV[convert_bookticker.py] --> ENG[C++ feature_dump] --> CMP[compare_cpp_features.py]
    GRID -. same rows .-> CMP
```

## 2. Definitions

```
mid           = (best_bid + best_ask) / 2                              ticks
imbalance     = (bid_qty - ask_qty) / (bid_qty + ask_qty)              in [-1, +1]
microprice    = (bid * ask_qty + ask * bid_qty) / (bid_qty + ask_qty)
micro_offset  = microprice - mid  =  (spread / 2) * imbalance          (exact identity, tested)

OFI of one quote update (Cont, Kukanov and Stoikov 2014)
  e = [bid >= prev_bid] * bid_qty - [bid <= prev_bid] * prev_bid_qty
    - [ask <= prev_ask] * ask_qty + [ask >= prev_ask] * prev_ask_qty
  summed over the updates in the window; positive means buying pressure

trade_flow    = sum over trades in the window of (+qty if the buyer was the aggressor, else -qty)
past_ret      = mid(t) - mid(t - window)
label(t, h)   = mid(t + h) - mid(t)                                     ticks

"_w" features use a longer trailing window (1 s); the others use one grid step (100 ms).
model         = label ~ intercept + sum(coef * feature)                 least squares, train rows only
IC            = Spearman rank correlation between prediction and realised label
R2 (out of sample) = 1 - SSE(model) / SSE(always predict the TRAIN mean)
```

The combined model leaves out `micro_offset` because it is exactly `(spread / 2) * imbalance`
and the spread is almost always one tick, so it only adds collinearity.

## 3. Rules that keep the result valid (and how each is enforced)

| Rule | How it is enforced |
|---|---|
| No lookahead: a feature at time t uses data up to t only | Grid uses the last quote at or before t. A test changes every quote and trade after time T and checks all rows up to T are identical. |
| Time-ordered split, never shuffled | `split_days`: train days, then a gap day, then test days. Tested. |
| Gap longer than the label horizon | The gap is a whole day, far longer than the longest horizon (60 s). |
| Only test-period numbers are results | Train numbers are reported separately and labelled as train. |
| Baseline is the train mean | `r2_oos` takes the baseline as an argument. A test and a mutation check guard against using the test mean. |
| Horizon chosen without looking at scores | The signal horizon is a command-line choice fixed in advance. (Choosing by score would always pick the shortest, since signals only decay.) |
| Stability shown | IC and R2 reported for every test day, not only pooled. |
| Costs compared | Predicted move in ticks is compared with the half-spread and with one basis point of price in ticks. |
| Bad data is visible, not hidden | Rows with a price or size off the tick or lot grid are dropped and counted in the results file. |
| Python equals the engine | `compare_cpp_features.py`: prices, sizes, mid, imbalance and microprice match the C++ book exactly on 300,000 real updates. |

## 4. Hand-off to the strategy

```mermaid
flowchart LR
    FIT[Fitted coefficients] --> JSON[signal.json<br/>horizon, intercept, coefficients,<br/>feature definitions, out-of-sample score]
    JSON --> CFG[Strategy config<br/>read by the C++ market maker]
```

The C++ side evaluates a linear formula with fixed coefficients. No Python runs inside the
backtest. `signal.json` carries the out-of-sample score and a caveat string with it.

## 5. Files

```
src/lobstar_research/load.py       read zips, convert to ticks and lots, validate, drop and count bad rows
src/lobstar_research/features.py   grid, features, labels (no lookahead by construction)
src/lobstar_research/fit.py        time split, least squares with train-only standardisation
src/lobstar_research/evaluate.py   IC, R2 vs train mean, hit rate, cost columns
src/lobstar_research/study.py      the study: fit, test per day, plots, signal.json  (python study.py --help)
tests/test_research.py             29 tests, hand-computed answers and planted-signal checks
tools/compare_cpp_features.py      check Python features against the C++ engine
findings/results.json              all numbers behind the write-up
findings/signal.json               hand-off to concept 04
findings/*.png                     decay by horizon, imbalance profile, stability by day
findings/FINDINGS.md               the written result
requirements.txt                   numpy, pandas, matplotlib
../../scripts/fetch_binance.py       download with checksum
../../scripts/convert_bookticker.py  bookTicker to event file for the C++ engine
../02-replay-latency/tools/feature_dump.cpp   engine features at marked update boundaries
```

## 6. Verification done

- 29 unit tests: OFI cases computed by hand, grid and window sums, forward labels, no-lookahead
  perturbation test, planted-signal recovery, pure noise scoring no better than the mean,
  split order and gap, metric edge cases, feature set and column order, loader rules (crossed
  book, time going backwards, off-grid values dropped and counted).
- **Mutation checks:** 20 deliberately broken versions of the code (OFI sign and comparison,
  searching after instead of before the grid time, flipped label, swapped microprice weights,
  flipped imbalance, one-step lookahead, window off by one, inverted aggressor sign, ignored
  gap, wrong R2 baseline, hit rate counting flat moves, missing feature scaling, keeping or
  not counting bad rows, redundant feature back in the combined model, and others). Two
  escaped at first and exposed real gaps in the tests: every R2 test used a baseline equal to
  the test mean, and nothing checked the combined model's feature list. A third problem was in
  the checking itself: one mutant stopped applying after a refactor and was silently skipped, so
  the mutants now target each copy of the code uniquely. All 20 are caught.
- **Cross-check with the C++ engine:** 300,000 real quote updates became 608,292 level events,
  were replayed by the engine, and the best prices and sizes match exactly (zero difference
  in mid, imbalance and microprice). Zero rejected events and zero spurious fills, so the
  event ordering never crossed the book. The same run under ASan and UBSan is identical.
- **Real data surprises found by the checks:** one quote row and 123 trade rows (out of about
  86 million quotes and 9.9 million trades) had prices or sizes off the grid, for example an
  ask of 26794.33 on a 0.1 tick market. They are dropped and counted.

## 7. What the result says (details and limits in FINDINGS.md)

At a 1 second horizon, on three held-out days, the book imbalance has an out-of-sample rank
correlation of about 0.38 with the next move (0.37 to 0.40 on each day), and the combined model
explains about 5% of the variance. Longer features add little beyond imbalance. The predicted
moves are a few ticks (about 0.1 basis point), which is far below a taker fee, so this is
information for quoting, not a standalone strategy.
