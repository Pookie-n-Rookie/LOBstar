# Learn: Signal Research

Each level goes one step deeper. Stop whenever you have what you need.

- Level 1: what a "signal" is, in plain words
- Level 2: what the order book can tell you (imbalance, microprice, order flow)
- Level 3: turning it into a fair test (grid, labels, no peeking)
- Level 4: the model and the scores (least squares, IC, R2)
- Level 5: the traps that make fake results
- Level 6: is it big enough to matter? (costs)
- Level 7: what we actually found, and what we did not
- Quiz at the end, with answers

---

## Level 1: What is a signal?

A **signal** is a number you can compute *now* that says something about what happens
*next*. A weather example: "the sky is dark grey" (now) says something about "it will rain in
an hour" (next). It is not certain, only more likely than usual.

Research means asking two questions honestly:

1. **Does it really say something?** Or did we only fool ourselves?
2. **Is it big enough to make money after costs?** Real but tiny is common.

The honest way to answer the first one is the **held-out test**: build the idea on some days,
then judge it on other days it has never seen. Like studying from last year's exam and being
marked on this year's.

```mermaid
flowchart LR
    A[Early days<br/>learn the rule] --> B[Gap day<br/>nothing touches it]
    B --> C[Later days<br/>judge the rule]
```

---

## Level 2: What can the order book tell you?

The order book lists everyone waiting to buy (bids) and sell (asks). At the very top:

```
asks   102.0   size  10      <- cheapest seller
bids   100.0   size  30      <- highest buyer
```

### Imbalance: a tug of war

Picture a tug of war. Thirty people pull on the buy side, ten on the sell side.

```
imbalance = (bid size - ask size) / (bid size + ask size)
          = (30 - 10) / (30 + 10) = +0.5
```

It runs from -1 (all sellers) to +1 (all buyers). **Why would it predict anything?** The
ten sellers at the top are a thin wall. If a few buyers arrive, the wall is eaten, and the
next price up is the new best ask: the price steps up. A thick wall of buyers behind makes
that more likely to stick.

### Microprice: the "fair price" leaning toward the thin side

```
microprice = (bid * ask size + ask * bid size) / (bid size + ask size)
           = (100 * 10 + 102 * 30) / 40 = 101.5          (the plain mid is 101)
```

It sits *closer to the ask* because the ask side is thin. The shift from the mid is
`+0.5`, and there is a neat identity: **microprice minus mid = (spread / 2) x imbalance**.
Check: (2 / 2) x 0.5 = 0.5. The tests verify this on random data. When the spread is
almost always exactly one tick, the microprice carries *no extra information* beyond the
imbalance. That is a finding in itself.

### Order flow imbalance (OFI): watching the changes

Imbalance looks at a still photo. OFI watches the movie. Each time the top of the book
changes, we ask: did that change add buying pressure or selling pressure?

```
e = [bid >= prev bid] * new bid size  - [bid <= prev bid] * old bid size
  - [ask <= prev ask] * new ask size  + [ask >= prev ask] * old ask size
```

Read it in pieces. A bid that rises, or stays and grows: buyers added, **positive**. A bid
that falls: the old buyers left, **negative** (the `- old bid size` term). An ask that falls
or grows: sellers added, **negative**. An ask that rises: sellers left, **positive**.

Worked example (these are in the tests):

| update | bid | ask | e | why |
|---|---|---|---|---|
| 0 | 100 x 5 | 102 x 7 | 0 | first update, nothing to compare |
| 1 | 101 x 5 | 102 x 7 | +5 | bid price rose, +5 new buyers; ask unchanged adds -7+7 = 0 |
| 2 | 101 x 8 | 102 x 7 | +3 | bid grew from 5 to 8 at the same price |
| 3 | 101 x 8 | 102 x 4 | +3 | ask shrank 7 to 4: sellers left |
| 4 | 100 x 8 | 102 x 4 | -8 | bid price fell: the 8 buyers at 101 left |
| 5 | 100 x 3 | 101 x 4 | -9 | ask fell to 101 (-4); bid size fell 8 to 3 (+3 - 8 = -5) |

Add up `e` over a window to get that window's OFI.

### Two more features

- **Trade flow:** in a window, total volume bought minus total volume sold, counting the
  *aggressor* (the side that crossed the spread). In the data, `is_buyer_maker = true` means
  the buyer was resting, so the aggressor was a seller.
- **Past move:** how much the mid changed just before. (Does the price continue or bounce back?)

---

## Level 3: Turning it into a fair test

### The grid

Quotes arrive at random moments, about 100 a second. To run a regression we need rows at
regular times. We take a **grid** every 100 ms and, at each grid time `t`, use **the last
quote at or before `t`**.

```mermaid
flowchart LR
    Q1[quote 0.05s] --> G0[grid 0.10s uses quote 0.05s]
    Q2[quote 0.14s] --> G1[grid 0.20s uses quote 0.14s]
    Q3[quote 0.23s] --> G2[grid 0.30s uses quote 0.23s]
```

"At or before" is the whole point of the next idea.

### No peeking (lookahead)

If a feature at time `t` uses even one quote from after `t`, the model sees the future and
looks brilliant for a reason that cannot exist in real trading. It is like checking tomorrow's
newspaper before today's bet.

We **prove** the code does not peek with a test: change every quote and trade after time T,
recompute, and check every feature up to T is *identical*. Only the labels (which are *allowed*
to look forward, they are the answer) change near the boundary.

### The label: what we try to predict

```
label(t, h) = mid(t + h) - mid(t)         in ticks
```

For `h = 1 second` that is "how much will the middle price move in the next second?". We try
several `h` (0.1 s up to 60 s) to see how fast the information fades.

---

## Level 4: The model and the scores

### Least squares in one picture

Draw the labels against a feature and fit the straight line that makes the squared gaps
smallest. Tiny worked example: `x = [1, 2, 3]`, `y = [2, 4, 5]`.

```
mean x = 2          mean y = 3.667
slope  = sum((x-2)(y-3.667)) / sum((x-2)^2) = (1.667 + 0 + 1.333) / 2 = 1.5
intercept = 3.667 - 1.5 * 2 = 0.667        predictions: 2.17, 3.67, 5.17
```

With many features it is the same idea in matrix form. We **standardise** each feature first
(subtract the training mean, divide by the training spread), using **training numbers only**,
so no feature dominates just because its units are big (OFI counts in thousands of lots,
imbalance lives in -1..1).

### Scoring on days the model never saw

**IC (information coefficient)** is the rank correlation between the prediction and what
really happened. It asks: when we predicted "more up", was it more up?

```
predictions  1 2 3 4         ranks of actual moves: 2 1 4 3
rank gaps d  1 1 1 1         rho = 1 - 6 * sum(d^2) / (n (n^2 - 1))
                                 = 1 - 6 * 4 / (4 * 15) = 0.6
```

Rank correlation is used because price moves have wild outliers, and ranks ignore how big
the outliers are.

**Out-of-sample R2** asks: how much better is the model than the dumbest rule, "always
predict the training average"?

```
R2 = 1 - (squared error of the model) / (squared error of the dumb rule)
```

`R2 = 0.05` means the model removes 5% of the squared error. It can be **negative**: a
useless model is worse than the average. The dumb rule's average must come from the *training*
days. Using the test days' own average quietly flatters the model. The code has a test and a
deliberate-breakage check for exactly this.

**Hit rate:** among times the price actually moved, how often did we get the direction right?

---

## Level 5: The traps that make fake results

| Trap | What goes wrong | What we did |
|---|---|---|
| **Lookahead** | A feature uses the future | Last quote at or before t; a perturbation test |
| **Shuffled split** | Neighbouring rows are near-copies, so a shuffled test set leaks the training set | Time-ordered split: train, gap day, test |
| **Overlapping labels** | The label for 60 s looks at the next 600 grid steps, so rows share 599 of 600 steps | A whole day gap; per-day scores, not a fake standard error |
| **Picking the best horizon on the test** | You tune to the answer sheet | Signal horizon fixed in advance (1 s, a typical quote lifetime) |
| **Wrong baseline** | R2 against the test average flatters the model | Baseline is the training average |
| **Bad data** | One broken row corrupts a feature | Rows off the price/size grid are dropped and counted |
| **Python and the engine disagree** | The research tests one thing, the engine runs another | Exact row-by-row comparison on 300,000 real updates |
| **Overfitting** | Great on train, bad on test | Train IC 0.349, test IC 0.379: no gap |

An example of "is the check itself good?": the first run of our deliberate-breakage test showed
the tests did not notice if R2 used the wrong baseline, because every R2 test happened to use a
baseline equal to the test average. We added a test where they differ.

---

## Level 6: Is it big enough to matter?

A real signal can still be worthless. Compare three sizes, all in **ticks** (one tick = $0.10):

```
typical predicted move (1 s)      2.5 ticks
half the spread (cost of a quick in-and-out at the touch)   about 0.5 ticks
one basis point (0.01%) of the price                         about 26 ticks
```

A taker pays the spread plus an exchange fee of several basis points (I believe about 4 bp for
takers on the regular tier, but that is from memory and not verified: check the current schedule).
2.5 ticks is about **a tenth of a basis point**. The edge is a small fraction of the fee. So as a
"buy when it says up" strategy, it loses.

Where it *can* help: a **market maker** is already quoting both sides and *earning* the spread
when it gets filled. The danger is being filled right before the price moves against it
(**adverse selection**). A signal that says "the bid is about to be hit and the price is falling"
lets the market maker step back, and that is worth ticks. That is concept 04.

---

## Level 7: What we actually found

On 9 days of real BTCUSDT futures (6 train, 1 gap, 3 test), 1 second horizon:

- Imbalance alone: **test IC 0.382**, R2 0.043. Combined with other features: IC 0.379, R2 0.050.
- Each test day: IC 0.398, 0.381, 0.367. Stable.
- The expected next-second move runs from **-6.5 ticks** (book almost all asks) to **+7.0 ticks**
  (almost all bids), and is near zero for a balanced book.
- The signal peaks around 1 s (IC 0.38) and fades to 0.14 by 30 s and 0.11 by 60 s.
- OFI alone (IC 0.18) and trade flow (0.11) are weaker than plain imbalance.
- The microprice offset equals imbalance in power (0.381 vs 0.382), as the identity predicts.

What it does **not** prove: anything about other days, other markets, other months; anything
about profit; anything about multi-level depth (the public history only has the best level).

### Advanced notes

- **Why not significance stars?** Rows overlap, so a naive standard error is far too small.
  Honest options: per-day scores (we do this), block bootstrap over days, or non-overlapping
  samples.
- **Linear fit vs rank score:** `past_ret` at 0.1 s has raw rank correlation +0.33, yet its
  least-squares line slopes negative, so the fitted model scores -0.33. Small moves tend to
  continue (many of them); big moves tend to reverse (few, but least squares weights them by
  size squared). Different metrics answer different questions.
- **Mechanical effects:** the feed reports bid and ask changes as separate updates, so one
  real move can appear as two half-tick steps. At 100 ms, scores partly reflect the feed.
- **Fragile quotes:** extreme imbalance often means a very thin best level about to vanish.
  Real information, but about fragility rather than hidden demand.
- **What would make it stronger:** multi-level depth, a time-varying model (volatility regimes),
  non-linear fits (but a held-out test decides), more days, other instruments.

---

## Quiz

1. Imbalance with bid size 12 and ask size 4?
2. Bid 100 x 12, ask 101 x 4: what is the microprice, and the offset from the mid?
3. Why does a feature at time t use "the last quote at or before t" and not the nearest quote?
4. OFI step: previous (bid 100 x 6, ask 101 x 5), new (bid 100 x 9, ask 101 x 5). What is e?
5. OFI step: previous (bid 100 x 9, ask 101 x 5), new (bid 99 x 4, ask 101 x 5).
6. Why split by time and leave a gap, instead of shuffling rows?
7. Predictions `[1, 2, 3]`, actual `[1, 3, 2]`. Spearman?
8. Test days average 2, train average 0, actual `[1, 2, 3]`. A model predicts 0 for every row. Out-of-sample R2 against the train average? Against the test average?
9. Train IC 0.35, test IC 0.38. Overfitting?
10. IC 0.38 but the predicted move is 0.1 basis point and a taker fee is several basis points. Is there a taker strategy?
11. Why was the signal horizon fixed in advance and not chosen as the best-scoring one?
12. (Harder) Why can't we report a t-statistic for the pooled IC by treating the rows as independent?
13. (Harder) Why is the microprice offset useless once you have the imbalance, on this data?

<details>
<summary>Answers</summary>

1. (12 - 4) / (12 + 4) = 0.5.
2. (100 x 4 + 101 x 12) / 16 = (400 + 1212) / 16 = 100.75. Mid is 100.5, offset +0.25 (check: spread/2 x imbalance = 0.5 x 0.5).
3. The nearest quote might be after t, which is peeking at the future. "At or before" uses only what was known at t.
4. The bid price is equal, so `+9 - 6 = +3` from the bid; the ask is unchanged in price and size, so `-5 + 5 = 0`. e = +3.
5. The bid price fell: `[bid >= prev]` is false, `[bid <= prev]` is true, so `-old bid size = -9`. Ask unchanged adds 0. e = -9 (the bid's new size 4 does not count because the bid price fell).
6. Neighbouring rows are near-copies. A shuffled split puts near-copies in both train and test, so the score reflects memory. The gap ensures no label spans the boundary.
7. Ranks of predictions 1,2,3; ranks of actual 1,3,2; d = 0, 1, 1 so sum d^2 = 2; rho = 1 - 6 x 2 / (3 x 8) = 0.5.
8. Against the train average (0): error of the model = 1+4+9 = 14, error of the baseline = 14, so R2 = 0. Against the test average (2): baseline error = 2, so R2 = 1 - 14/2 = -6. The wrong baseline makes a null model look terrible (and in other cases a poor model look good), which is why the baseline must be fixed to the train average.
9. No. Test is not worse than train. Overfitting shows as a train score well above the test score.
10. No. The expected move is a small fraction of the cost (a tenth of a basis point against several). The value is in quoting, not crossing.
11. Because signals only decay with horizon, the best-scoring horizon is always the shortest one, which says nothing about what the strategy needs. Choosing on the scores also tunes to the answer sheet.
12. Rows overlap: the 60 s label of one row shares 599 of 600 steps with the next, so the effective number of independent samples is far smaller than the row count and the t-statistic would be hugely overstated. Use per-day scores or a day-level bootstrap.
13. They are identical up to a constant: microprice - mid = (spread / 2) x imbalance, and the spread is one tick almost all the time, so it is the imbalance times a constant. The score for the two was 0.381 and 0.382.

</details>

---

## Code map

| Idea | File |
|---|---|
| Download | `scripts/fetch_binance.py` |
| Read and clean data | `src/lobstar_research/load.py` |
| Grid, features, labels | `src/lobstar_research/features.py` |
| Time split, least squares | `src/lobstar_research/fit.py` |
| IC, R2, hit rate | `src/lobstar_research/evaluate.py` |
| The whole study | `src/lobstar_research/study.py` |
| Tests | `tests/test_research.py` |
| Compare with the C++ engine | `tools/compare_cpp_features.py`, `../02-replay-latency/tools/feature_dump.cpp` |
| The result | `findings/FINDINGS.md` |
