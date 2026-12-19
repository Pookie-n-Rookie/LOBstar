#!/usr/bin/env python3
"""Run the market-making experiments and collect the results into one JSON file.

Each experiment is a list of configurations. Each configuration is one `mm_backtest` command line run
over a set of days. Everything is recorded: the exact arguments, the per-day results, and the totals.

  tune      grid over beta and pull tolerance, on TRAIN days only (this is where parameters are chosen).
            A negative tolerance means "join the touch only if the model expects at least that many ticks
            in our favour"; a positive one means "join unless the model expects that much against us".
  headline  the chosen parameters on the TEST days (nothing is tuned on these)
  signal    signal off vs on
  markouts  how the price moves after our fills, out to 30 minutes (the accounting cross-check)
  latency   order and cancel delay
  fee       maker fee, including zero and a rebate
  model     conservative vs proportional queue model

Example:
  python3 run_sweeps.py --exe build/concepts/04-market-making/mm_backtest \
      --signal concepts/03-signal-research/findings/signal.json --events-dir /data/events \
      --train 2023-06-05 2023-06-06 --test 2023-06-08 2023-06-09 2023-06-10 \
      --beta 1 --tolerance 0.5 --out findings/experiments.json headline signal latency fee model
"""
import argparse
import concurrent.futures as cf
import json
import os
import subprocess
import sys
import tempfile


def run_config(exe, signal, days, extra):
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as t:
        out = t.name
    cmd = [exe, signal, *days, *extra, "--out", out]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"failed: {' '.join(cmd)}\n{r.stderr}")
    with open(out) as f:
        data = json.load(f)
    os.unlink(out)
    return cmd, data


def totals(data):
    d = data["days"]
    keys = ["fills", "bought_btc", "sold_btc", "spread_usd", "inventory_usd", "fees_usd", "equity_usd",
            "liquidation_cost_usd", "equity_after_liquidation_usd", "fills_trade_at_price",
            "fills_trade_through", "fills_quote_through", "orders_sent", "cancels_sent"]
    t = {k: sum(x[k] for x in d) for k in keys}
    t["worst_day_equity_usd"] = min(x["equity_usd"] for x in d)
    t["max_drawdown_usd"] = max(x["max_drawdown_usd"] for x in d)
    t["max_abs_position_btc"] = max(x["max_abs_position_btc"] for x in d)
    t["days_positive"] = sum(1 for x in d if x["equity_usd"] > 0)
    t["days"] = len(d)
    marks = []
    for i, m0 in enumerate(d[0]["markouts"]):
        n = sum(x["markouts"][i]["fills"] for x in d)
        lots = sum(x["markouts"][i]["lots"] for x in d)
        mean = sum(x["markouts"][i]["mean_ticks"] * x["markouts"][i]["fills"] for x in d) / n if n else 0.0
        by_lot = sum(x["markouts"][i]["mean_ticks_by_lot"] * x["markouts"][i]["lots"] for x in d) / lots if lots else 0.0
        marks.append({"horizon_s": m0["horizon_s"], "fills": n, "lots": lots, "mean_ticks": mean,
                      "mean_ticks_by_lot": by_lot})
    t["markouts"] = marks
    t["markout_usd"] = [m["mean_ticks_by_lot"] * m["lots"] * 0.1 * 0.001 for m in marks]  # ticks x lots x $/tick x BTC/lot
    return t


def experiments(a):
    train = a.train
    test = a.test
    base = ["--beta", str(a.beta), "--tolerance", str(a.tolerance)]
    ex = {}
    ex["tune"] = [(f"beta={b} tol={tol}", train, ["--beta", str(b), "--tolerance", str(tol)])
                  for b in (1.0, 1.5, 2.0) for tol in (1.0, 0.0, -1.0, -2.0, -3.0)]
    ex["tune"] += [(f"beta=1.0 tol={tol}", train, ["--beta", "1", "--tolerance", str(tol)])
                   for tol in (-4.0, -5.0, -6.0, -8.0, -10.0, -12.0, -15.0, -20.0)]
    ex["headline"] = [("chosen parameters", test, base + ["--time-decisions", "--curve"])]
    ex["signal"] = [("signal off: always join the touch", test, ["--beta", "0", "--tolerance", "1"]),
                    ("signal on: join unless it says no", test, ["--beta", "1", "--tolerance", "1"]),
                    ("signal on: strict entry (chosen)", test, base)]
    long_h = ["--markouts", "0.1,1,10,60,300,1800"]
    ex["markouts"] = [("chosen: strict entry", test, base + long_h),
                      ("signal on: join unless it says no", test, ["--beta", "1", "--tolerance", "1"] + long_h),
                      ("signal off: always join the touch", test, ["--beta", "0", "--tolerance", "1"] + long_h)]
    ex["latency"] =[(f"latency {ms} ms", test, base + ["--latency-ms", str(ms)]) for ms in (0, 1, 5, 20, 50)]
    ex["fee"] = [(f"maker fee {fee} bp", test, base + ["--fee-bps", str(fee)]) for fee in (-0.5, 0, 1, 2)]
    ex["model"] = [("conservative queue model", test, base + ["--model", "conservative"]),
                   ("proportional queue model", test, base + ["--model", "proportional"])]
    return ex


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--exe", required=True)
    p.add_argument("--signal", required=True)
    p.add_argument("--events-dir", required=True)
    p.add_argument("--train", nargs="+", required=True, help="day names, e.g. 2023-06-05")
    p.add_argument("--test", nargs="+", required=True)
    p.add_argument("--beta", type=float, default=1.0)
    p.add_argument("--tolerance", type=float, default=1.0)
    p.add_argument("--jobs", type=int, default=2)
    p.add_argument("--out", required=True)
    p.add_argument("names", nargs="+")
    a = p.parse_args()

    ex = experiments(a)
    unknown = [n for n in a.names if n not in ex]
    if unknown:
        sys.exit(f"unknown experiment(s): {unknown}; choose from {list(ex)}")

    results = {}
    if os.path.exists(a.out):
        with open(a.out) as f:
            results = json.load(f)
    for name in a.names:
        todo = ex[name]
        print(f"== {name}: {len(todo)} configuration(s)", flush=True)

        def job(item):
            label, days, extra = item
            paths = [os.path.join(a.events_dir, d + ".lobev") for d in days]
            cmd, data = run_config(a.exe, a.signal, paths, extra)
            return {"label": label, "days": days, "args": extra, "result": data, "totals": totals(data)}

        with cf.ThreadPoolExecutor(max_workers=a.jobs) as pool:
            rows = list(pool.map(job, todo))
        results[name] = rows
        for r in rows:
            t = r["totals"]
            m = t["markouts"][1] if len(t["markouts"]) > 1 else {"mean_ticks": 0.0, "mean_ticks_by_lot": 0.0}
            print(f"  {r['label']:<34} equity ${t['equity_usd']:>9.2f}  spread ${t['spread_usd']:>8.2f}  "
                  f"inventory ${t['inventory_usd']:>9.2f}  fees ${t['fees_usd']:>7.2f}  fills {t['fills']:>7}  "
                  f"markout 1s {m['mean_ticks']:>6.2f}/fill {m['mean_ticks_by_lot']:>6.2f}/lot  "
                  f"days>0 {t['days_positive']}/{t['days']}", flush=True)
        os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
        with open(a.out, "w") as f:
            json.dump(results, f)


if __name__ == "__main__":
    main()
