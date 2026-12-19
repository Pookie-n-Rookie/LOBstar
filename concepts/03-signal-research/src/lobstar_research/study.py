"""Run the signal study: fit on early days, score on later held-out days.

    python -I concepts/03-signal-research/src/lobstar_research/study.py --days 2023-06-01 ... --out findings

Everything reported as a result comes from the test days. Numbers from the training days are
labelled "train" and are only there to show how much a model overfits.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from lobstar_research import evaluate, features, fit, load  # noqa: E402

FEATURES = features.FEATURE_NAMES


TRAIN_STRIDE = 10   # fit on every 10th grid row: neighbouring rows share most of their label


def stack(datasets, horizon, stride=1):
    Xs, ys, sp = [], [], []
    for ds in datasets:
        y = ds.labels[horizon]
        m = evaluate.usable(ds.X, y, ds.valid)
        Xs.append(ds.X[m][::stride]); ys.append(y[m][::stride]); sp.append(ds.spread[m][::stride])
    return (np.vstack(Xs).astype(np.float64), np.concatenate(ys).astype(np.float64),
            np.concatenate(sp).astype(np.float64))


def day_rows(ds, horizon):
    """Usable rows of one day for one horizon: (features, labels, spread), all float64."""
    y = ds.labels[horizon]
    m = evaluate.usable(ds.X, y, ds.valid)
    return ds.X[m].astype(np.float64), y[m].astype(np.float64), ds.spread[m].astype(np.float64)


def model_sets():
    sets = {name: [name] for name in FEATURES}
    sets["combined"] = list(features.COMBINED_NAMES)
    return sets


def fmt(h):
    """Horizon in seconds as a short stable key: 0.1 -> '0.1', 5.0 -> '5'."""
    return f"{h:g}"


def run(days, step_ms, horizons_s, n_train, gap, n_test, raw, cache, signal_horizon_s, window_s):
    if signal_horizon_s not in horizons_s:
        raise ValueError("the signal horizon must be one of the studied horizons")
    train_days, test_days = fit.split_days(days, n_train, gap, n_test)
    horizons = [int(round(h * 1000 / step_ms)) for h in horizons_s]
    window_steps = int(round(window_s * 1000 / step_ms))
    data = {}
    dropped = {}
    for d in train_days + test_days:
        q, tr = load.load_day("BTCUSDT", d, raw, cache)
        data[d] = features.build_day(q, tr, step_ms, horizons, window_steps)
        dropped[d] = {"quotes": q.dropped_rows, "trades": tr.dropped_rows}
        print(f"loaded {d}: {len(q):,} quotes, {len(tr.t_ms):,} trades, "
              f"dropped {q.dropped_rows} + {tr.dropped_rows} malformed rows", flush=True)

    train = [data[d] for d in train_days]
    test = [data[d] for d in test_days]
    idx = {n: i for i, n in enumerate(FEATURES)}
    out = {"horizons": {}}

    profile_rows = None
    for hs, h in zip(horizons_s, horizons):
        Xtr, ytr, _ = stack(train, h, TRAIN_STRIDE)
        base = float(ytr.mean())
        res = {"train_rows": int(len(ytr)), "train_mean_move_ticks": base, "models": {}, "raw_feature_ic": {}}
        tdays = [day_rows(ds, h) for ds in test]          # held-out rows, one entry per test day
        if hs == signal_horizon_s:
            profile_rows = (np.concatenate([t[0][:, idx["imbalance"]] for t in tdays]),
                            np.concatenate([t[1] for t in tdays]))

        for name, cols in model_sets().items():
            ci = [idx[c] for c in cols]
            model = fit.fit_ols(Xtr[:, ci], ytr, cols)
            train_score = evaluate.score(ytr, model.predict(Xtr[:, ci]), base, np.ones(len(ytr)))
            by_day, ys, ps, sps = [], [], [], []
            for d, (X, y, sp) in zip(test_days, tdays):
                p = model.predict(X[:, ci])
                by_day.append({"day": d, **evaluate.score(y, p, base, sp)})
                ys.append(y); ps.append(p); sps.append(sp)
            pooled = evaluate.score(np.concatenate(ys), np.concatenate(ps), base, np.concatenate(sps))
            raw, icpt = model.raw_coefficients()
            ics = [r["ic"] for r in by_day]
            res["models"][name] = {
                "features": cols,
                "coef_raw": dict(zip(cols, map(float, raw))),
                "intercept": icpt,
                "train_ic": train_score["ic"],
                "test": pooled,
                "test_by_day": by_day,
                "test_ic_min": float(np.min(ics)), "test_ic_max": float(np.max(ics)),
                "test_ic_days_positive": int(np.sum(np.array(ics) > 0)),
            }
        yall = np.concatenate([t[1] for t in tdays])
        for n in FEATURES:
            res["raw_feature_ic"][n] = evaluate.spearman(np.concatenate([t[0][:, idx[n]] for t in tdays]), yall)
        out["horizons"][fmt(hs)] = res
        del tdays
        c = res["models"]["combined"]
        print(f"h={hs:>5g}s  combined: test IC {c['test']['ic']:+.4f} (days {c['test_ic_min']:+.3f}..{c['test_ic_max']:+.3f})  "
              f"R2 {c['test']['r2']:+.5f}  train IC {c['train_ic']:+.4f}", flush=True)

    # The horizon handed to the strategy is fixed IN ADVANCE from how long a quote typically
    # rests, not picked by looking at scores. (Picking the best-scoring horizon would always pick
    # the shortest one, because the signal only decays with horizon.)
    pick = signal_horizon_s
    out["selected"] = {"horizon_s": pick, "chosen_by": "fixed in advance (typical quote lifetime), not by score"}

    # Conditional profile: mean future move by imbalance bucket on the test days.
    ph = pick
    imb, yte = profile_rows
    edges = np.linspace(-1, 1, 11)
    prof = []
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (imb >= lo) & ((imb < hi) | ((hi == 1.0) & (imb <= hi)))
        if m.sum() > 100:
            prof.append({"lo": float(lo), "hi": float(hi), "rows": int(m.sum()),
                         "mean_move_ticks": float(yte[m].mean()), "sem": float(yte[m].std() / np.sqrt(m.sum()))})
    out["imbalance_profile"] = {"horizon_s": ph, "buckets": prof}

    out["meta"] = {
        "symbol": "BTCUSDT (USD-M perpetual futures)",
        "source": "Binance public data (data.binance.vision), bookTicker and aggTrades",
        "train_days": train_days, "gap_days": gap, "test_days": test_days,
        "grid_ms": step_ms, "horizons_s": horizons_s, "features": FEATURES,
        "long_window_s": window_s, "combined_features": features.COMBINED_NAMES,
        "tick_usd": load.TICK, "lot_btc": load.LOT,
        # Cost context: one basis point (0.01%) of the price, measured in ticks.
        "one_bp_in_ticks_test": float(np.mean(np.concatenate([d.mid[d.valid] for d in test])) / 1e4),
        "malformed_rows_dropped": dropped,
        "mean_spread_ticks_test": float(np.mean(np.concatenate([d.spread[d.valid] for d in test]))),
        "generated": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d"),
    }
    return out


def write_signal_json(out, path: Path):
    """Hand-off file for the market maker: a linear formula with fixed coefficients."""
    hs = out["selected"]["horizon_s"]
    m = out["horizons"][fmt(hs)]["models"]["combined"]
    sig = {
        "description": "Predicted mid-price change in ticks over horizon_s seconds: intercept + sum(coef * feature)",
        "horizon_s": hs,
        "grid_ms": out["meta"]["grid_ms"],
        "intercept": m["intercept"],
        "coefficients": m["coef_raw"],
        "long_window_s": out["meta"]["long_window_s"],
        "feature_definitions": {
            "ofi": "sum of order flow imbalance of quote updates over the last grid step, in lots",
            "imbalance": "(bid_qty - ask_qty) / (bid_qty + ask_qty) at the grid time",
            "trade_flow": "signed aggressor volume over the last grid step, in lots (+ buy)",
            "past_ret": "mid change over the last grid step, in ticks",
            "ofi_w": "like ofi, summed over the last long_window_s seconds",
            "trade_flow_w": "like trade_flow, over the last long_window_s seconds",
            "past_ret_w": "like past_ret, over the last long_window_s seconds",
        },
        "fitted_on_days": out["meta"]["train_days"],
        "out_of_sample": {"days": out["meta"]["test_days"], "ic": m["test"]["ic"], "r2": m["test"]["r2"],
                          "mean_abs_pred_ticks": m["test"]["mean_abs_pred_ticks"]},
        "caveat": "Research estimate on a few days of one instrument. Not a promise of future behaviour.",
    }
    path.write_text(json.dumps(sig, indent=2))


def make_plots(out, folder: Path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    hs = sorted(float(k) for k in out["horizons"])
    fig, ax = plt.subplots(figsize=(9, 4.2))
    for name in features.FEATURE_NAMES + ["combined"]:
        ys = [out["horizons"][fmt(h)]["models"][name]["test"]["ic"] for h in hs]
        ax.plot(hs, ys, marker="o", lw=2.5 if name == "combined" else 1.2, label=name)
    ax.axhline(0, color="k", lw=0.8)
    ax.set_xscale("log"); ax.set_xticks(hs); ax.set_xticklabels([fmt(h) for h in hs])
    ax.set_xlabel("label horizon (seconds)"); ax.set_ylabel("out-of-sample IC (Spearman)")
    ax.set_title("Signal decay on held-out days")
    ax.legend(fontsize=8, loc="center left", bbox_to_anchor=(1.01, 0.5), frameon=False)
    fig.tight_layout(); fig.savefig(folder / "decay_by_horizon.png", dpi=130); plt.close(fig)

    p = out["imbalance_profile"]["buckets"]
    fig, ax = plt.subplots(figsize=(7, 4))
    x = [(b["lo"] + b["hi"]) / 2 for b in p]
    ax.errorbar(x, [b["mean_move_ticks"] for b in p], yerr=[2 * b["sem"] for b in p], marker="o", capsize=3)
    ax.axhline(0, color="k", lw=0.8)
    ax.set_xlabel("book imbalance at time t"); ax.set_ylabel(f"mean mid change over next {out['imbalance_profile']['horizon_s']} s (ticks)")
    ax.set_title("What the imbalance says about the next move (test days, bars = 2 s.e.)")
    fig.tight_layout(); fig.savefig(folder / "imbalance_profile.png", dpi=130); plt.close(fig)

    sel = fmt(out["selected"]["horizon_s"])
    days = out["horizons"][sel]["models"]["combined"]["test_by_day"]
    fig, ax = plt.subplots(figsize=(7, 4))
    ax.bar([d["day"][5:] for d in days], [d["ic"] for d in days])
    ax.axhline(0, color="k", lw=0.8)
    ax.set_ylabel("IC"); ax.set_title(f"Stability across test days (combined model, {sel} s horizon)")
    fig.tight_layout(); fig.savefig(folder / "stability_by_day.png", dpi=130); plt.close(fig)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--start", default="2023-06-01")
    ap.add_argument("--days", type=int, default=10)
    ap.add_argument("--n-train", type=int, default=6)
    ap.add_argument("--gap", type=int, default=1)
    ap.add_argument("--n-test", type=int, default=3)
    ap.add_argument("--step-ms", type=int, default=100)
    ap.add_argument("--horizons", type=float, nargs="+", default=[0.1, 0.5, 1, 5, 10, 30, 60])
    ap.add_argument("--signal-horizon", type=float, default=1.0,
                    help="horizon (s) of the signal handed to the market maker; fixed in advance")
    ap.add_argument("--window", type=float, default=1.0, help="long trailing window (s) for the _w features")
    ap.add_argument("--raw", default="data/raw")
    ap.add_argument("--cache", default="data/cache")
    ap.add_argument("--out", default="concepts/03-signal-research/findings")
    ap.add_argument("--replot", action="store_true", help="redraw plots from an existing results.json")
    a = ap.parse_args()

    if a.replot:
        folder = Path(a.out)
        make_plots(json.loads((folder / "results.json").read_text()), folder)
        print(f"redrew plots in {folder}")
        return

    d0 = dt.date.fromisoformat(a.start)
    days = [(d0 + dt.timedelta(days=i)).isoformat() for i in range(a.days)]
    out = run(days, a.step_ms, a.horizons, a.n_train, a.gap, a.n_test, Path(a.raw), Path(a.cache),
              a.signal_horizon, a.window)
    folder = Path(a.out); folder.mkdir(parents=True, exist_ok=True)
    (folder / "results.json").write_text(json.dumps(out, indent=2))
    write_signal_json(out, folder / "signal.json")
    make_plots(out, folder)
    print(f"wrote results.json, signal.json and plots to {folder}")


if __name__ == "__main__":
    main()
