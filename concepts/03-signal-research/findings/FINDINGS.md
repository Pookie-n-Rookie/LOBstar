# Finding: what the order book says about the next second

**Question.** Does the size of the best bid versus the best ask predict where the price goes
next, on data the model has never seen, and is the move big enough to matter?

**Short answer.** Yes, clearly and consistently, but the moves are tiny. The best-bid versus
best-ask imbalance predicts the next second's mid-price change on three held-out days with a
rank correlation of about 0.38. The typical predicted move is about 2.5 ticks, roughly a tenth
of a basis point, which is far below any normal taker fee. This is information for *where to
quote*, not a standalone trading strategy.

## Data and method

| | |
|---|---|
| Instrument | BTCUSDT USD-M perpetual futures, Binance |
| Source | Binance public data files (best bid/ask changes and aggregated trades), non-commercial licence |
| Days | 2023-06-01 to 2023-06-10, about 86 million quote updates and 9.9 million trades in the 9 days used |
| Train | 2023-06-01 to 06-06 (fit only here) |
| Gap | 2023-06-07 (left out so no label can overlap the test period) |
| Test | 2023-06-08, 06-09, 06-10 (every number below is from these days) |
| Sampling | every 100 ms, using the last quote at or before that time |
| Labels | mid-price change over the next 0.1, 0.5, 1, 5, 10, 30 or 60 seconds, in ticks (one tick is $0.10) |
| Model | least squares on train rows (every 10th grid row), applied unchanged to test days |
| Score | Spearman rank correlation (IC) and R2 against "always predict the train average" |

Features: order book imbalance, microprice offset, order flow imbalance (OFI), signed trade
volume, and the past mid move, each over 100 ms and over 1 s. Definitions are in
[../learn.md](../learn.md) and the [diagram](../architecture.png). The research features equal the C++ engine's
features exactly on 300,000 real updates.

## Result 1: it works, and it is stable

Combined model, 1 second horizon:

| | Train | Test day 06-08 | 06-09 | 06-10 | All test |
|---|---|---|---|---|---|
| IC | 0.349 | 0.398 | 0.381 | 0.367 | **0.379** |
| R2 vs train mean | | 0.061 | 0.060 | 0.043 | **0.050** |

The test score is not worse than the train score, so the model is not overfitted, and all
three days agree.

![imbalance profile](imbalance_profile.png)

The price follows the imbalance monotonically. When almost all the size is on the bid
(imbalance above 0.8), the mid rises 7.0 ticks on average over the next second. When almost all
is on the ask, it falls 6.5 ticks. Near a balanced book, the move is within a third of a tick.

## Result 2: it decays with horizon, and peaks around one second

![decay](decay_by_horizon.png)

| Horizon | 0.1 s | 0.5 s | 1 s | 5 s | 10 s | 30 s | 60 s |
|---|---|---|---|---|---|---|---|
| Test IC (combined) | 0.233 | 0.356 | **0.379** | 0.320 | 0.248 | 0.139 | 0.107 |
| Test R2 | 0.026 | 0.047 | **0.050** | 0.035 | 0.024 | 0.010 | 0.006 |

The information is mostly gone after about 30 seconds. It is weaker at 0.1 s than at 1 s: a
tenth of a second is often too short for the price to move at all.

## Result 3: most of it is the imbalance itself

At 1 s the imbalance alone scores IC 0.382 and R2 0.043. Adding all the other features raises R2
to 0.050 and leaves IC unchanged (0.379). Order flow imbalance on its own is weaker (IC 0.18;
0.27 over a 1 s window), and signed trade volume weaker still (0.11). The microprice offset
scores identically to the imbalance (0.381 against 0.382), as it must: it equals half the spread
times the imbalance, exactly, and the spread is one tick almost all the time (mean 1.02).

## Is it big enough to trade? No, not by itself

- The typical predicted move at 1 s is **2.5 ticks**. The mean spread is 1.02 ticks, so the
  prediction exceeds half a spread on about 90% of rows.
- But one basis point of price is **about 26 ticks** here. The predicted move is about a tenth
  of a basis point.
- A taker crossing the spread pays that spread plus an exchange fee of several basis points.
  I believe the regular-tier schedule is on the order of 4 bp for takers and 2 bp for makers, but
  that figure is from memory and has **not been verified**: check the current schedule. Even a
  fee ten times smaller would still exceed the predicted move.

So the right use is the one in concept 04: a market maker who is already quoting can use the
imbalance to lean its quotes and to avoid being filled just before the price moves against it.
Whether that earns money depends on queue position, fill rates and fees, which concept 04
simulates.

## Limits (read these before quoting any number)

1. **Three test days, one instrument, one month.** The days agree with each other, but this is
   not evidence about other markets or other regimes.
2. **The significance of the pooled IC is not quantified.** Neighbouring rows overlap heavily
   (a 60 s label shares 599 of 600 steps with the next row), so a standard error computed as if
   rows were independent would be far too small. Per-day scores are the honest measure of spread.
3. **Quotes with tiny size.** Extreme imbalances often come from a very thin best level that is
   about to be consumed or cancelled. That is real information, but it is also partly a
   statement about fragile quotes, not about hidden demand.
4. **Mechanical effects at 100 ms.** The data reports bid and ask changes as separate updates,
   so one price move can appear as two half-tick steps. Scores at the shortest horizon are partly
   a property of the feed. This is why the strategy uses a longer horizon (1 s).
5. **A linear fit scored by rank correlation can disagree with itself.** Past move at 0.1 s has
   a raw rank correlation of +0.33 with the next move (small moves tend to continue), yet its
   fitted line slopes the other way (rare large moves tend to reverse, and least squares is
   dominated by them), so the fitted model scores -0.33. Both numbers are real. They measure
   different things.
6. **Only the best level is available** in the public history, so multi-level depth features
   are not tested. The live recorder can capture depth for a future comparison.
7. **Data quality:** one quote row and 123 trade rows (out of about 86 million and 9.9 million)
   had a price or size off the tick or lot grid, for example an ask of 26794.33 on a 0.1 tick
   market. They were dropped and counted.
8. **The signal horizon (1 s) was fixed before looking at scores**, as the typical lifetime of a
   resting quote. Picking the best-scoring horizon would always have picked the shortest one.

## Reproduce

```
python scripts/fetch_binance.py --symbol BTCUSDT --start 2023-06-01 --days 10
python concepts/03-signal-research/src/lobstar_research/study.py        # about 5 minutes after first load
```

Numbers: [results.json](results.json). Hand-off to the strategy: [signal.json](signal.json).
Data source and terms: Binance public data (data.binance.vision); the raw files are not
redistributed here.
