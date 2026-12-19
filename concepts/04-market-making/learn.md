# Concept 04: Market making, from zero to the details

## 1. The plain-language version

A market maker is a shop that always has two prices on the shelf: one it will buy at (the bid) and one it will sell
at (the ask). The ask is higher. If a buyer and a seller both show up, the shop keeps the gap, the spread.

The catch: the shop doesn't choose who shows up. If the price is about to fall, the people who arrive are
sellers who already know it, so the shop buys at its bid and the price then drops. That is **adverse selection**:
the fills you get are biased towards the bad ones.

## 2. The words

| Word | Meaning |
|---|---|
| Bid / ask | The best price someone will buy / sell at |
| Spread | ask minus bid. Here usually one tick ($0.10) |
| Passive order | Sits in the book and waits to be hit |
| Queue position | Orders at one price fill in arrival order. Joining late means waiting behind everyone |
| Inventory | How much we hold (long positive, short negative) |
| Skew | Moving our prices to encourage trades that reduce inventory |
| Markout | Price move after a fill, from the fill price. The direct measure of adverse selection |
| Post-only | An order that is rejected rather than trading on arrival |

## 3. Why a simulator is hard

To say "this strategy would have made money" you must say when your orders would have filled. The data shows
what happened to *other* people's orders. Rules for the gap:

1. When you join a price, everything already there is ahead of you.
2. A trade at your price eats the queue from the front. Only the excess reaches you.
3. If the price trades past yours, you were reached.
4. Cancels ahead of you may help you, but we can't see which ones. Be conservative: assume they don't.

Mistakes here are the main way backtests lie. That is why the simulator has 25 tests with hand-worked answers.

## 4. What happened

- Quoting at the best price with no signal: you are almost always at the back of the queue, so you fill only
  when the *whole* level trades out, which is exactly when the price moves away. Loss: about $1,190 a day.
- With the signal (the 1-second price prediction from concept 03) used only to stay away when it says "bad":
  much better, still negative.
- Stricter: only quote when it expects 10+ ticks in our favour. About break-even, and the profit shows up minutes
  later, not within a second. A fee of 1 bp makes it a loss.

**Lesson:** a real predictive signal is not a business. The edge per trade (0.4 bp) is smaller than the cost
of trading. Professionals pay near-zero or negative fees, and have deeper data and queue priority.

## 5. Advanced notes

- Equity identity: `equity = Σ side·(mid_before − price)·qty  +  Σ position·Δmid  −  fees`. Each fill gets "spread
  captured" measured against the last mid; everything after is "inventory". It matches `cash + pos·mid − fees`
  exactly (tested on random paths).
- Markouts are measured against the mid **in force** at fill + h. Using the next quote's mid would peek
  at the future; a test catches it.
- Event ordering at equal timestamps matters: trades first, then quotes; arrivals due at exactly the event
  time are processed *after* it.
- Tuning discipline: parameters picked on train days, never on test days. The strict-entry setting came from a
  grid of 23 on two days, so even the train number is optimistic.
- Mutation testing: 35 deliberate bugs were injected one at a time; 3 slipped through at first, which exposed
  three missing tests (clamp hid a double-counting bug; ask side never tested; latency never tested end to end).
- Things I would do next: depth data (queue position beyond the best level), real maker fees, more days and a
  significance test, Avellaneda-Stoikov skew and spread, and an honest latency model with variable delay.

## 6. The strategy, step by step

Every time the best price or a trade changes, the strategy runs one small pure function, `decide_quotes`:

1. **Reservation price.** Start from the mid price, add the signal's predicted move (scaled by `beta`), and subtract
   a penalty for the inventory I already hold (`skew`). If I am long, I lean towards selling.
2. **Wanted quotes.** Put a bid a half-spread below the reservation price and an ask a half-spread above it.
3. **Clamp to the touch.** Never quote worse than the best price. Depth behind the best price is unknown in this
   data, so quoting behind it would be guesswork.
4. **Pull or join.** The tolerance decides whether to be there at all. With the chosen setting of -10 ticks I join
   the bid only if the model expects at least 10 ticks in my favour. A looser setting joins almost always.
5. **Throttle.** New quotes are sent at most every 100 ms, but pulling a quote is never throttled, because being
   stuck in a bad quote is the expensive mistake.

A separate **risk manager** wraps this: a position limit, a stop that latches once the loss limit is hit, and a stale
data guard that pulls everything if no update has arrived for 2 seconds.

## 7. How to read the results

- **Equity** is profit including the value of any inventory still held. It splits exactly into the spread captured
  on fills, the change in the mid while holding inventory, and fees.
- **Markout** asks, for each fill, "where was the mid a moment later?" Negative means the price moved against me
  right after I traded, which is adverse selection. The chosen variant is hurt in the first seconds and recovers over
  minutes, which is why its profit is a slow bounce and not the one-second edge the signal was built for.
- **Latency sweep.** Delaying orders by 0 to 50 ms steadily reduces the number of fills, but the equity changes are
  within noise for a result this small.
- **Two queue models.** The conservative model assumes cancels ahead of me never help. The proportional model
  assumes they do in proportion. Both give small positive numbers for the chosen variant, which is reassuring but
  not proof.

## 8. Quiz

1. Why does joining late make fills worse, not just rarer?
2. What does a negative markout at one second tell you?
3. Why is the equity identity worth testing on random paths?
4. Why pick parameters on train days and report on test days?
5. Why is a real signal with a 0.38 rank correlation still not a profitable strategy here?

Answers: (1) at the back of the queue you fill only when the whole level trades, which is when price is leaving;
(2) the price tends to move against fills right after they happen; (3) a wrong accounting rule would hide inside
the totals, and random paths hit cases hand-picked ones miss; (4) otherwise the result is overfitted to the days
used to choose it; (5) the edge per trade (about 0.4 bp) is smaller than any realistic fee.

## 9. Code map

| File | Role |
|---|---|
| `include/lobstar/strategy.hpp` | `decide_quotes` and the `Strategy` class (throttling, pulls) |
| `include/lobstar/exchange_sim.hpp` | Queue-aware top-of-book simulator and fill causes |
| `include/lobstar/pnl.hpp` | Equity identity and markout tracker |
| `include/lobstar/risk.hpp` | Position limit, kill switch, stale-data guard |
| `include/lobstar/signal.hpp`, `src/signal.cpp` | Signal model from concept 03's `signal.json` |
| `src/backtest.cpp` | Replay loop that wires it all together |
| `tools/mm_backtest.cpp` | Command-line backtest |
| `tools/run_sweeps.py`, `tools/plot_findings.py` | Experiments and charts |
| `findings/FINDINGS.md` | The full write-up with limits |

