# Market making: findings

**Short version.** A passive market maker on BTCUSDT perpetual futures, using the signal from concept 03 and a
queue-aware exchange simulator, **does not make a meaningful profit**. Quoting at the touch with no signal loses
about $1,190 a day. The signal cuts the loss by a factor of nine, and a strict entry rule turns it into
roughly break-even before fees (+$59 over three days). Any realistic fee wipes that out. The signal works, mainly by
telling the maker when *not* to quote. This is a measured negative result, and the reasons are below.

All numbers come from `experiments.json` in this folder, produced by `tools/run_sweeps.py`. Re-running gives the
same numbers (the backtest is deterministic).

## Setup

| | |
|---|---|
| Data | Binance USD-M futures BTCUSDT `bookTicker` (best bid/ask) and `aggTrades`, June 2023, public history |
| Train days (parameters chosen here) | 2023-06-05, 06-06 |
| Test days (nothing tuned here) | 2023-06-08, 06-09, 06-10 |
| Signal | concept 03 linear model, 1 s horizon, fitted on 06-01 to 06-06 |
| Order size / position limit | 0.010 BTC per quote, 0.100 BTC maximum position |
| Fees | 0 bp unless stated (the sweep shows the effect). Fee levels are **not verified**: treat any value as an assumption |
| Latency | 0 unless stated |
| Machine | AMD Ryzen 5 5600H, GCC 13.3 `-O3 -march=native`, WSL2 |

The simulator models only the best level. A passive order joins the back of the displayed queue, loses queue
ahead of it when trades print at its price, and fills fully when the market trades through it. See
[`../learn.md`](../learn.md) for every rule.

## Results on the three test days

![signal effect](signal_effect.png)

| Variant | Equity | Spread term | Inventory term | Fills | Days positive |
|---|---:|---:|---:|---:|:--:|
| Signal off, always join the touch | −$3,571 | +$105 | −$3,675 | 183,995 | 0/3 |
| Signal on, join unless it says no | −$404 | +$17 | −$421 | 39,350 | 0/3 |
| Signal on, strict entry (chosen on train days) | **+$59** | −$11 | +$70 | 6,063 | 3/3 |

"Spread term" is what we earn by filling away from the mid. "Inventory term" is the change in the mid while we
hold a position. The two add up exactly to equity (this is unit-tested). The pattern is the textbook one:
the spread income is small and the loss is adverse selection, being filled right before the price moves away.

The chosen variant is "join the touch only when the model expects at least 10 ticks in our favour". Parameters
were picked on the train days from a grid of 23 settings: the highest train equity (+$10.5 over two days, which is
itself close to zero). The best value sat on a plateau (−10, −12, −15 all gave about +$10), but I looked at many
settings on two days, so treat even the train result as optimistic.

### Per day (chosen variant)

| Day | Equity | Fills | Max drawdown |
|---|---:|---:|---:|
| 06-08 | +$20.09 | 684 | $16.03 |
| 06-09 | +$9.69 | 593 | $14.47 |
| 06-10 | +$29.43 | 4,786 | $30.28 |

Maximum position never exceeded 0.109 BTC and averaged 0.03 to 0.04 BTC. Three positive days is a
small sample: nothing here is statistically significant, and no significance test was run.

## Fees decide everything

The chosen variant traded about **$1.55 million of notional** over the three days. That makes the gross edge about
**0.38 basis points** of notional. Any maker fee above that turns it negative:

| Maker fee | Equity |
|---|---:|
| −0.5 bp (rebate) | +$137 |
| 0 bp | +$59 |
| 1 bp | −$96 |
| 2 bp | −$251 |

Standard retail maker fees on this venue are, from memory and unverified, around 2 bp. At that level the strategy
loses. A rebate would be needed, and rebates normally go to high-volume accounts, not to a project like this.

## Where the profit comes from, and why I distrust it

![markouts](markout_curves.png)

Markout is the price move after a fill, measured from the fill price (negative means against us).

- Right after a fill the price moves *against* the chosen variant (−4 ticks at 1 s, −7 at 10 s).
- It recovers later: about −2 ticks at 60 s and +2.5 ticks at 5 minutes.
- So the small profit is a **slow bounce over minutes**, not the 1-second edge the signal was built for. We are
  filled when the book is thin and the price has dipped, and the price tends to come back.

This cross-checks the accounting. For the two losing variants, the sum of long-horizon markouts matches reported
equity closely (−$437 vs −$404, −$3,557 vs −$3,571). For the chosen variant the match is loose ($14 at 30 minutes
vs $59), which fits a result this small being dominated by noise.

## Latency and the queue model

| Latency (orders and cancels) | Equity | Fills |
|---|---:|---:|
| 0 ms | +$59 | 6,063 |
| 1 ms | +$36 | 5,761 |
| 5 ms | +$81 | 4,673 |
| 20 ms | +$37 | 2,096 |
| 50 ms | +$52 | 1,206 |

Equity does **not** fall steadily with latency, and I would not read anything into the ordering: the changes are
within noise for a result this small. Fills do fall steadily, because a slower order arrives later and misses
trades. Latency therefore cost activity here; its effect on profit cannot be separated from noise.

Fill model: the "proportional" queue assumption (cancels ahead of us are assumed to be spread evenly through the
queue) gives +$71 against +$59 for the conservative one. The result does not depend much on this choice.

## Speed of the strategy step

The strategy step (signal update, decision, order management) was timed per quote update over 29.4 million updates
on the three test days: **median about 31 ns, 99th percentile about 215 to 246 ns, 99.9th about 480 to 570 ns**.
Maximum values of about 0.5 ms are operating-system interruptions, not the code. This is the cost of the step
alone, with data already in memory, not an end-to-end trading latency.

## Limits, stated plainly

- **Three test days, one instrument, one month.** Nothing is significant. June 2023 was a quiet period.
- **Best level only.** The public history has no deeper book, so queue position is an approximation. A real
  exchange would give different fills, and the fill model is the biggest assumption in this study.
- **We never move the market.** Our orders do not change what other participants do.
- **Fees are assumed, not verified**, and rebates are shown only for illustration.
- **Parameters were picked from 23 settings on two days.** The test days were not used for choosing anything, but
  the same signal was fitted on days that include the train days.
- **Paper only.** Nothing here has traded real money.

## Reproduce

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
python scripts/fetch_binance.py --symbol BTCUSDT --start 2023-06-01 --days 10 --kinds bookTicker aggTrades --out data/raw
python scripts/convert_bookticker.py <bookTicker zip> <day>.lobev --trades <aggTrades zip>     # per day
python concepts/04-market-making/tools/run_sweeps.py --exe build/concepts/04-market-making/mm_backtest \
  --signal concepts/03-signal-research/findings/signal.json --events-dir <dir of .lobev files> \
  --train 2023-06-05 2023-06-06 --test 2023-06-08 2023-06-09 2023-06-10 \
  --beta 1 --tolerance -10 --out experiments.json tune headline signal markouts latency fee model
```

Raw Binance files are not redistributed (non-commercial licence); only these aggregate results are published,
with the source credited.
