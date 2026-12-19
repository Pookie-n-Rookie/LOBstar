#!/usr/bin/env python3
"""Draw the two findings charts from findings/experiments.json (aggregates only).

  signal_effect.png    test-day equity for signal off / permissive / strict entry, and the fee sensitivity
  markout_curves.png   average price move after our fills, per lot, out to 30 minutes

    python plot_findings.py findings/experiments.json findings/
"""
import json
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

INK, MUTED, GRID = "#1f2933", "#6b7785", "#e4e7eb"
C = {"off": "#8a94a0", "perm": "#d9822b", "strict": "#2f6fb5"}


def usd(v):
    return f"{'−' if v < 0 else ''}${abs(v):,.0f}"


def style(ax):
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color(GRID)
    ax.tick_params(colors=MUTED, labelsize=9)
    ax.grid(axis="y", color=GRID, lw=0.8)
    ax.set_axisbelow(True)


def main(src, out):
    d = json.loads(Path(src).read_text())
    out = Path(out)

    # 1. signal effect + fee sensitivity
    fig, (a, b) = plt.subplots(1, 2, figsize=(11, 4.2), gridspec_kw={"width_ratios": [1.1, 1]})
    sig = d["signal"]
    names = ["signal off\n(always join)", "signal on\n(join unless it says no)", "signal on\n(strict entry)"]
    vals = [r["totals"]["equity_usd"] for r in sig]
    bars = a.bar(names, vals, color=[C["off"], C["perm"], C["strict"]], width=0.5)
    for rect, v in zip(bars, vals):
        a.annotate(usd(v), (rect.get_x() + rect.get_width() / 2, v),
                   xytext=(0, 5 if v >= 0 else -14), textcoords="offset points", ha="center", color=INK, fontsize=10)
    a.set_ylim(min(vals) * 1.15, 300)
    a.axhline(0, color=INK, lw=0.8)
    a.set_title("Equity over three test days, zero fees", loc="left", color=INK, fontsize=11)
    a.set_ylabel("USD", color=MUTED)
    style(a)

    fee = d["fee"]
    fx = [float(r["label"].split()[2]) for r in fee]
    fy = [r["totals"]["equity_usd"] for r in fee]
    b.plot(fx, fy, color=C["strict"], lw=2, marker="o", ms=6, mfc="white", mew=2)
    for x, y in zip(fx, fy):
        b.annotate(usd(y), (x, y), xytext=(0, 9), textcoords="offset points", ha="center", color=INK, fontsize=9)
    b.axhline(0, color=INK, lw=0.8)
    b.set_xticks(fx)
    b.set_xlabel("maker fee, basis points (negative = rebate)", color=MUTED)
    b.set_title("Strict-entry variant versus fee", loc="left", color=INK, fontsize=11)
    style(b)
    fig.tight_layout()
    fig.savefig(out / "signal_effect.png", dpi=150)
    plt.close(fig)

    # 2. markout curves
    fig, ax = plt.subplots(figsize=(8.5, 4.4))
    keys = [("signal off: always join the touch", "off", "signal off"),
            ("signal on: join unless it says no", "perm", "signal on, permissive"),
            ("chosen: strict entry", "strict", "signal on, strict entry")]
    for label, k, text in keys:
        row = next(r for r in d["markouts"] if r["label"] == label)
        m = row["totals"]["markouts"]
        xs = list(range(len(m)))
        ys = [x["mean_ticks_by_lot"] for x in m]
        ax.plot(xs, ys, color=C[k], lw=2, marker="o", ms=5)
        ax.annotate(text, (xs[-1], ys[-1]), xytext=(8, 0), textcoords="offset points", va="center", color=INK, fontsize=9)
    hs = [x["horizon_s"] for x in d["markouts"][0]["totals"]["markouts"]]
    ax.set_xticks(range(len(hs)))
    ax.set_xticklabels([f"{h:g} s" for h in hs])
    ax.axhline(0, color=INK, lw=0.8)
    ax.set_xlim(-0.2, len(hs) + 1.4)
    ax.set_ylabel("ticks per lot (1 tick = $0.10)", color=MUTED)
    ax.set_xlabel("time after the fill", color=MUTED)
    ax.set_title("Where the price goes after we are filled (negative = against us)", loc="left", color=INK, fontsize=11)
    style(ax)
    fig.tight_layout()
    fig.savefig(out / "markout_curves.png", dpi=150)
    plt.close(fig)


if __name__ == "__main__":
    main(*sys.argv[1:3])
