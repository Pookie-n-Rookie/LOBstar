# Learn: The Order Book

Read this top to bottom. Each section goes one step deeper. Stop whenever you have what
you need, and come back for the next level later.

- Level 1: what it is, in plain words
- Level 2: the rules, with a worked example you can follow by hand
- Level 3: how our code stores it (and why not the obvious way)
- Level 4: the tricks that make it fast
- Level 5: traps, limits, and what real exchanges do differently
- Quiz at the end, with answers

---

## Level 1: What is an order book?

Imagine a market stall where people line up to trade one item.

- **Buyers** stand on the left, and each holds a sign: "I'll pay at most 99."
- **Sellers** stand on the right, and each holds a sign: "I'll sell for at least 101."
- Nobody trades yet, because nobody agrees on a price. The gap in the middle is the **spread**.

That crowd of people with signs is the **order book**. An exchange keeps one for every
product (a share, a coin, a future).

```mermaid
flowchart LR
    subgraph BUYERS[Bids: people who want to buy]
        B1[99 : 10 + 5]
        B2[98 : 7]
    end
    subgraph SELLERS[Asks: people who want to sell]
        A1[101 : 6]
        A2[102 : 8 + 4]
    end
    BUYERS --- GAP[spread = 101 - 99 = 2] --- SELLERS
```

Words you will see again and again:

| Word | Meaning |
|---|---|
| **Order** | One person's request: side, price, quantity, and an id |
| **Bid** | A buy order |
| **Ask** (or offer) | A sell order |
| **Best bid** | The highest price any buyer offers (99 above) |
| **Best ask** | The lowest price any seller asks (101 above) |
| **Spread** | Best ask minus best bid |
| **Mid price** | The halfway point between them: (99 + 101) / 2 = 100 |
| **Limit order** | "Trade at this price or better, otherwise wait in line" |
| **Market order** | "Trade right now at whatever price is available" |
| **Resting order** | A limit order waiting in the book |
| **Aggressor** | The order that arrives and triggers a trade |
| **Tick** | The smallest allowed price step (for example 0.01) |

A **trade** happens when a buyer and a seller agree: a new order arrives that can be
matched with a waiting one on the other side.

---

## Level 2: The rules (and a worked example)

Matching follows two rules, called **price-time priority**:

1. **Price first.** Buyers who offer more get served first. Sellers who ask less get
   served first. The best price always goes first.
2. **Then time.** At the same price, whoever arrived first goes first. It is a queue.

And one more rule that surprises people:

3. **The trade happens at the price of the order that was already waiting**, not the
   price of the newcomer. A buyer willing to pay 105 who meets a seller asking 101 pays 101.

### Worked example

Starting book (the numbers in brackets are order ids):

```
ASKS   price   queue (oldest first)
       102     [5: 8 units] [6: 4 units]      level total 12
       101     [3: 6 units]                   level total 6
------------------------------------------------ spread 2
BIDS   99      [1: 10 units] [2: 5 units]     level total 15
       98      [4: 7 units]                   level total 7
```

Best bid 99, best ask 101, mid 100.

**Event A. A buyer arrives: order 9, buy 10 units, limit price 102.**

- Cheapest seller is at 101: order 3 has 6 units. Trade 6 at **101**. Order 3 is gone.
- Next cheapest is 102, and 102 is allowed by the buyer's limit. The oldest there is
  order 5 with 8 units. Buyer still needs 4. Trade 4 at **102**. Order 5 has 4 left.
- Buyer is fully filled, so nothing rests.

```
ASKS   102     [5: 4 units] [6: 4 units]
BIDS   99      [1: 10] [2: 5]      98 [4: 7]
```

New best ask is 102 and the spread grew to 3. Two trades were produced:
(resting 3, aggressor 9, price 101, qty 6) and (resting 5, aggressor 9, price 102, qty 4).

**Event B. A seller arrives: order 10, sell 12 units, market order.**

- A market order accepts any price. Best bid is 99, and the oldest there is order 1 with
  10 units. Trade 10 at 99. Order 1 is gone.
- Still 2 to sell. Next in line at 99 is order 2. Trade 2 at 99. Order 2 has 3 left.

**Event C. Order 5 is cancelled.** Order 5 leaves the 102 queue. Order 6 is now first.

### Three more behaviours

- **Partial fill:** a limit order that is only partly matched rests the remainder, with
  the same limit price.
- **Market order leftovers are discarded.** If the book runs dry, the unfilled part
  disappears. (Our book does this, and so do many venues.)
- **Modify:** reducing the size of an order keeps your place in the queue. Changing the
  price or raising the size sends you to the back, because otherwise people could jump
  the queue by editing.

---

## Level 3: How the code stores it

### The obvious way, and why we do not use it

The textbook approach is a sorted map from price to a list of orders: `std::map<Price, std::list<Order>>`.
It is correct and easy to read. **We actually build exactly that, as the reference book
in `tests/reference_book.hpp`**, and use it to check the fast one.

It is slow for three reasons:
- Every map node and list node is a separate heap allocation. Allocation costs
  hundreds of cycles and the time varies.
- Nodes are scattered in memory, so following links means **cache misses** (the CPU
  waits on slow memory instead of working).
- Finding or inserting a price takes O(log n) steps through a tree.

### The fast way: replace pointers with arrays

```mermaid
flowchart TB
    subgraph LADDER[Price ladder: one array per side]
        L0[index 0 : price 95]
        L1[index 1 : price 96]
        L4[index 4 : price 99]
        L5[...]
    end
    L4 --> Q1[order 1] --> Q2[order 2]
    POOL[(Order pool: one big preallocated array)]
    Q1 -.lives in.-> POOL
    Q2 -.lives in.-> POOL
    IDX[Id index: order id to pool slot] --> POOL
    BM[Bitmap: which levels are non-empty] -.finds best price.-> LADDER
```

**Idea 1. Prices are integers, and the price is the array index.**
Prices are counted in ticks (whole numbers), so `index = price - min_price`. Finding a
price level is one subtraction and one array lookup. No search at all. Using floating
point for prices would be a mistake: 0.1 + 0.2 is not exactly 0.3, so two prices that
should be equal might not be.

**Idea 2. Each level is a queue of orders.** The queue is a linked list, but the links
are **array indexes into the pool**, not memory pointers. The list is "intrusive": the
links live inside the order itself, so no extra node is needed.

**Idea 3. One pool owns all orders.** At startup we allocate every order we will ever
need in one array. "Allocating" an order means taking a slot off a free list (one step),
and "freeing" means putting it back (one step). The heap is never touched while trading.

**Idea 4. An id index for fast cancel.** A cancel message says "cancel order 1234", not
"cancel the order at price 99, position 2". A hash table maps the id to its pool slot, so
we jump straight to it, unlink it from its queue, done. O(1).

**Idea 5. A bitmap finds the best price.** We need "the highest bid" and "the lowest ask"
all the time. Scanning the ladder for the first non-empty level would be slow in a quiet
market. So we keep one bit per level (1 = has orders), and find the first or last set
bit.

### Walking through "add an order" in code terms

```mermaid
flowchart TB
    A[add_limit id side price qty] --> V{valid?<br/>qty > 0, id unused,<br/>price inside window,<br/>pool not full}
    V -- no --> R[return a Status code]
    V -- yes --> M[match: walk the other side<br/>from the best price]
    M --> T[each fill appends a Trade<br/>and shrinks the resting order]
    T --> D{remainder left?}
    D -- yes --> P[rest: take a pool slot,<br/>link at back of its level,<br/>set bitmap bit, record id]
    D -- no --> E[done]
    P --> E
```

Where to read it: `OrderBook::add_limit`, `match` and `rest` in `src/order_book.cpp`.

---

## Level 4: The tricks that make it fast

### Trick A: the two-level (really multi-level) bitmap

Say a side has 8 levels and we use 8 bits, one per level. Levels 1 and 6 hold orders:

```
bit index:   7 6 5 4 3 2 1 0
bit value:   0 1 0 0 0 0 1 0
```

- **Lowest set bit** = best ask = bit 1. CPUs have a single instruction for "count
  trailing zeros", so this is one step.
- **Highest set bit** = best bid = bit 6, using "count leading zeros".

A real word holds 64 bits. For thousands of levels we use several words, so we need a
fast way to find the first non-zero word. Solution: a second bitmap on top, where each
bit says "this word below is non-zero". Repeat until one word remains.

```mermaid
flowchart TB
    T[Top: 1 word<br/>bit k = word k below is non-empty]
    M[Middle words]
    B[Bottom words: one bit per price level]
    T --> M --> B
```

With 64 bits per word, three tiers cover 262,144 levels, and finding the best price
costs three instructions. Code: `include/lobstar/level_bitmap.hpp`.

### Trick B: the id table with no deletion problems

A hash table maps `order id -> pool slot`. We use **open addressing** (everything in one
flat array, no linked buckets) and **linear probing** (if a slot is taken, try the next).

Deleting is the tricky part. If you just empty a slot, a later lookup that probed
through it would stop early and wrongly say "not found". Common fix: leave a
"tombstone", but tombstones slowly clog the table. We instead use **backward-shift
deletion**: after removing an entry, we slide the following entries of that probe run
back to fill the hole, if that moves them closer to their ideal slot. The table stays
clean forever. The table is at most half full, so probe runs stay very short.
Code: `include/lobstar/id_index.hpp`.

### Trick C: cache lines

Memory moves between RAM and the CPU in **cache lines** of 64 bytes. Touch one byte and
the whole 64 bytes come along. So:

- Our `Order` is exactly **32 bytes**: two orders per cache line. When we walk a queue or
  fill an order, its neighbour often arrives for free.
- `Level` is 16 bytes: four per cache line.
- Links are 4-byte indexes, not 8-byte pointers, which makes everything smaller.
- A `static_assert` in the code fails the build if someone grows `Order` past 32 bytes.

### Trick D: no surprises on the hot path

- No `new`, no `malloc`, no `std::vector` growth while trading. Allocation time is
  unpredictable and fast systems hate unpredictability.
- Trades are appended to a vector that was reserved up front. (If you let it grow
  without clearing, it would allocate. That is why `clear_trades()` exists.)
- Errors are returned as small status codes, not exceptions.

### Measured, on this machine

From `bench_book` (AMD Ryzen 5 5600H, GCC 13.3, `-O3 -march=native`, inside WSL2):

| Operation | p50 | p99 | p99.9 |
|---|---|---|---|
| add, rests in book | ~30 ns | ~150 ns | ~430 ns |
| add, matches | ~39 ns | ~180 ns | ~450 ns |
| cancel | ~20 ns | ~39 ns | ~110 ns |
| market order | ~39 ns | ~108 ns | ~200 ns |

Around 40 million operations per second in the untimed run. Read these honestly:

- The test book stayed small (tens of orders), so everything sat in cache.
- WSL2 is a virtual machine, so the worst case (tens of microseconds) is mostly the
  operating system interrupting, not our code.
- Timing has a granularity of about 10 ns. Differences smaller than that mean nothing.
- Averages hide the tail. That is why we show p99 and p99.9.

Our first benchmark run is a useful lesson. Its median add took about 108 ns. That run
had two flaws: the id table was sized for a million orders (32 MB), and the generated
workload let the book grow to about 38,000 resting orders. Fixing both (a 4 MB table and
a workload where cancels hit live orders, so the book stays small) cut the median to
about 30 ns. The code did not change, only how much memory it touched. We did not
separate the two causes, so we cannot say how much each contributed. The takeaway is the
general one: benchmark results depend on the working-set size as much as on the code, so
always state the setup.

---

## Level 5: Traps, limits, and the real world

**How do we know it is correct?** Speed means nothing if the answers are wrong.
- `tests/test_book.cpp`: each market rule above is a test.
- `tests/fuzz_book.cpp`: feeds the same million random operations to the fast book and
  the simple reference book and demands identical trades and identical book state after
  every step. Every run prints its random seed, so any failure can be replayed.
- `OrderBook::validate()` checks internal invariants: links consistent, totals match,
  bitmap matches reality, id table matches pool, book not crossed.
- We **broke the book on purpose five ways** (wrong comparison, forgotten total update,
  forgotten bitmap clear, and so on) and checked the tests catch each one. A test suite
  that never fails proves nothing, so we made sure it can.
- Everything also runs under the address and undefined-behaviour sanitizers.

**Known limits of version one**
- **Fixed price window.** Prices outside `[min_price, min_price + num_levels)` are
  rejected. Real prices drift. A later version re-centres the window.
- **Single product, single thread.**
- **No self-trade prevention, no order types beyond limit and market** (no
  immediate-or-cancel limit, no fill-or-kill, no stop orders, no hidden quantity).
- **Modify semantics are one choice among several.** Venues differ on what keeps your
  place in the queue. Ours follows the common rule.
- **Quantities are 32-bit**, and level totals are 64-bit so they cannot overflow.

**What real exchanges do differently**
- They publish a feed of *events* (add, delete, execute, replace) with order ids, and
  rebuilding the book from that feed is exactly our job in concept 02. Nasdaq's ITCH
  format is the classic example.
- Matching engines may run on specialised hardware, with kernel bypass networking.
  We skip that, and say so.
- Real systems also handle trading halts, auctions at open and close, and many more
  order types.

---

## Quiz

Try each before you open the answer.

1. A book has asks 101 (qty 6) and 102 (qty 12), and a buyer sends a limit order: buy 10 at 101. What trades, and what happens to the rest?
2. Same book. The buyer sends a **market** order for 10 instead. What differs?
3. Why are prices stored as integers?
4. Two sellers are at 101. Seller A arrived first with 5 units, seller B second with 5. A buyer takes 7. Who trades what?
5. Why must a size increase lose queue position, while a size decrease may keep it?
6. Why use array indexes instead of pointers for the order links?
7. What problem would a plain "empty the slot" delete cause in a linear-probing hash table?
8. In the bitmap, how do we find the best bid versus the best ask?
9. Why compare against a second, slow, simple book in the fuzzer?
10. The median latency of an operation is 30 ns but p99.9 is 430 ns. Which number matters more for a system that must never be slow, and why?
11. (Harder) If the market moves far from the price window, what happens to new orders, and how would you fix it?

<details>
<summary>Answers</summary>

1. Buy 10 at limit 101 trades only the 6 available at 101 (at price 101). The other 4 cannot trade at 102 (above the limit), so they rest as a bid at 101. The spread then flips: best bid 101, best ask 102.
2. A market order has no limit. It trades 6 at 101, then 4 at 102. Nothing rests.
3. Floating point cannot represent most decimals exactly, so equal prices might compare unequal. Integers compare exactly and can index an array directly.
4. A trades 5 first, then B trades 2 (A arrived first). B keeps 3.
5. If you could raise size without losing position, anyone could join the front of the queue with a tiny order and then inflate it. Lowering size cannot hurt anyone behind you.
6. Indexes are half the size (4 bytes versus 8), stay valid if the array is moved, and pack more orders into each cache line.
7. A later lookup that probed past the emptied slot would stop there and wrongly report "not found". Tombstones or backward-shift deletion fix it.
8. Best bid is the highest set bit (count leading zeros). Best ask is the lowest set bit (count trailing zeros).
9. A simple version is easy to verify by eye. If the fast and slow versions ever disagree, one of them has a bug, and the slow one is far more likely to be right.
10. The p99.9. A system that must never be slow cares about its worst moments, and one in a thousand operations being 14 times slower can cost a trade. The median only tells you about the typical case.
11. They are rejected (`PriceOutOfRange`). A fix is to re-centre the window: when the best price nears an edge, allocate a new ladder around the current price and move the existing levels across, ideally during a quiet moment.

</details>

---

## Code map

| Idea | File |
|---|---|
| Prices, quantities, ids, status codes | `include/lobstar/types.hpp` |
| Bitmap for best price | `include/lobstar/level_bitmap.hpp` |
| Preallocated order pool | `include/lobstar/order_pool.hpp` |
| Id to slot hash table | `include/lobstar/id_index.hpp` |
| The book itself | `include/lobstar/order_book.hpp`, `src/order_book.cpp` |
| The slow, simple reference | `tests/reference_book.hpp` |
| Rule tests | `tests/test_book.cpp` |
| Random comparison against the reference | `tests/fuzz_book.cpp` |
| Latency benchmark | `bench/bench_book.cpp` |
