"use client";
import { Bars, Card, COLORS, Lines, type Series } from "./charts";
import type { Experiments, Row, SignalResults } from "@/lib/findings";

const usd = (v: number) => (v < 0 ? "−$" : "+$") + Math.abs(v).toLocaleString("en-US", { maximumFractionDigits: 0 });
const usd2 = (v: number) => (v < 0 ? "−$" : "+$") + Math.abs(v).toFixed(2);
const fix = (d: number) => (v: number) => v.toFixed(d);

function Section({ id, title, lead, children }: { id: string; title: string; lead: string; children: React.ReactNode }) {
  return (
    <section id={id} className="mt-16 scroll-mt-20">
      <p className="eyebrow text-accent">{title === "Signal research" ? "Part 1" : "Part 2"}</p>
      <h2 className="mt-1 text-2xl font-bold tracking-tight">{title}</h2>
      <p className="mt-2 max-w-3xl text-muted">{lead}</p>
      <div className="mt-6 grid gap-4 lg:grid-cols-2">{children}</div>
    </section>
  );
}

function pick(rows: Row[] | undefined, label: string) {
  return rows?.find((r) => r.label === label);
}

export default function ResultsView({ sig, exp }: { sig: SignalResults | null; exp: Experiments | null }) {
  if (!sig && !exp) {
    return (
      <main className="mx-auto max-w-3xl px-6 py-16">
        <h1 className="text-2xl font-bold">No results found</h1>
        <p className="mt-3 text-muted">
          Expected concepts/03-signal-research/findings/results.json and concepts/04-market-making/findings/experiments.json. Run the studies first (see the README).
        </p>
      </main>
    );
  }

  // ---- signal ----
  const hs = sig ? Object.keys(sig.horizons).sort((a, b) => Number(a) - Number(b)) : [];
  const hLabels = hs.map((h) => `${h} s`);
  const icOf = (model: string) => hs.map((h) => sig!.horizons[h].models[model]?.test?.ic ?? null);
  const one = sig?.horizons["1"]?.models["combined"];

  // ---- market making ----
  const signalRows = exp?.signal;
  const variants = [
    { key: "signal off: always join the touch", name: "signal off", color: COLORS.gray },
    { key: "signal on: join unless it says no", name: "signal on,\npermissive", color: COLORS.orange },
    { key: "signal on: strict entry (chosen)", name: "signal on,\nstrict entry", color: COLORS.blue },
  ];
  const headline = exp?.headline?.[0];
  const markoutRows = exp?.markouts;
  const horizonLabels = markoutRows?.[0]?.totals.markouts.map((m) => (m.horizon_s >= 60 ? `${m.horizon_s / 60} min` : `${m.horizon_s} s`)) ?? [];

  const tune = (exp?.tune ?? []).map((r) => {
    const m = /beta=([\d.]+) tol=(-?[\d.]+)/.exec(r.label)!;
    return { beta: Number(m[1]), tol: Number(m[2]), eq: r.totals.equity_usd, fills: r.totals.fills };
  });
  const betas = [...new Set(tune.map((t) => t.beta))].sort();
  const tuneSeries: Series[] = betas.map((b, i) => {
    const pts = tune.filter((t) => t.beta === b).sort((p, q) => p.tol - q.tol);
    return { name: `β ${b}`, color: [COLORS.blue, COLORS.orange, COLORS.gray][i % 3], xs: pts.map((p) => p.tol), ys: pts.map((p) => p.eq) };
  });

  const curves: Series[] = (headline?.result.days ?? []).map((d, i) => {
    const c = d.equity_curve ?? [];
    const step = Math.max(1, Math.floor(c.length / 300));
    const pts = c.filter((_, k) => k % step === 0);
    const t0 = c[0]?.[0] ?? 0;
    return { name: d.file.replace(".lobev", "").slice(5), color: [COLORS.blue, COLORS.orange, COLORS.green][i % 3], xs: pts.map((p) => (p[0] - t0) / 3600), ys: pts.map((p) => p[1]) };
  });

  return (
    <main className="mx-auto max-w-6xl px-6 py-12">
      <p className="eyebrow text-accent">Measured results</p>
      <h1 className="mt-2 text-4xl font-bold tracking-tight">Results</h1>
      <p className="mt-3 max-w-3xl text-lg text-muted">
        Everything here is read from the saved result files, nothing is typed in by hand. Data: Binance USD-M futures BTCUSDT, June 2023 (public history, used for research only).
        Parameters were chosen on earlier days; the numbers below are from three later days that were not used to choose anything.
      </p>

      <div className="mt-8 flex flex-wrap gap-2">
        {[["#signal", "Signal research"], ["#market-making", "Market making"], ["#limits", "Limits"]].map(([h, l]) => (
          <a key={h} href={h} className="rounded-full border border-line bg-panel px-3.5 py-1.5 text-xs text-muted transition hover:border-line2 hover:text-ink">
            {l}
          </a>
        ))}
      </div>
      {one?.test || headline ? (
        <div className="mt-8 grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
          {[
            one?.test ? [one.test.ic.toFixed(2), "rank correlation", "1 s ahead, held-out days"] : null,
            pick(signalRows, variants[0].key) ? [usd(pick(signalRows, variants[0].key)!.totals.equity_usd), "signal off", "equity, three test days, zero fees"] : null,
            pick(signalRows, variants[2].key) ? [usd(pick(signalRows, variants[2].key)!.totals.equity_usd), "signal on, strict", `${pick(signalRows, variants[2].key)!.totals.fills.toLocaleString("en-US")} fills, zero fees`] : null,
            headline?.result.days[0]?.decision_ns ? [`${headline.result.days[0].decision_ns!.p50.toFixed(0)} ns`, "strategy step, median", "per quote update, data in memory"] : null,
          ].map((t) =>
            t ? (
              <div key={t[1]} className="card p-4">
                <div className="num mono text-2xl font-semibold">{t[0]}</div>
                <div className="eyebrow mt-1.5 !text-ink/90">{t[1]}</div>
                <div className="mt-1 text-[11px] text-muted">{t[2]}</div>
              </div>
            ) : null,
          )}
        </div>
      ) : null}

      {sig ? (
        <Section id="signal" title="Signal research" lead="Does the shape of the order book say anything about the next price move? Yes, reliably, but the move is small.">
          <Card title="Rank correlation by horizon, held-out days" note="The model's prediction against the real move that followed. Weak at 0.1 s, strongest near 1 s, fades by a minute.">
            <Lines
              ariaLabel="Held-out rank correlation by horizon"
              xLabels={hLabels}
              fmt={fix(2)}
              yLabel="rank correlation"
              series={[
                { name: "combined", color: COLORS.blue, ys: icOf("combined") },
                { name: "imbalance only", color: COLORS.gray, ys: icOf("imbalance") },
              ]}
            />
          </Card>
          <Card title="Expected move by book state, 1 second ahead" note="Average price move (in ticks of $0.10) after the book was lopsided one way or the other.">
            <Bars
              ariaLabel="Expected move by order book imbalance"
              height={260}
              fmt={fix(1)}
              items={sig.imbalance_profile.buckets.map((b) => ({
                label: b.lo.toFixed(1),
                value: b.mean_move_ticks,
                color: b.mean_move_ticks >= 0 ? COLORS.green : COLORS.red,
                tip: `imbalance ${b.lo} to ${b.hi}: ${b.mean_move_ticks.toFixed(2)} ticks (${b.rows.toLocaleString("en-US")} samples)`,
              }))}
            />
          </Card>
          {one?.test_by_day ? (
            <Card title="Same result on each held-out day, 1 second" note="Stability matters more than the average.">
              <Bars ariaLabel="Rank correlation per held-out day" fmt={fix(2)} items={one.test_by_day.map((d) => ({ label: d.day.slice(5), value: d.ic, color: COLORS.blue }))} />
            </Card>
          ) : null}
          {one?.test ? (
            <Card title="What it adds up to" note="The honest reading of the same numbers.">
              <dl className="grid grid-cols-2 gap-y-3 text-sm">
                <dt className="text-muted">Rank correlation</dt><dd className="num text-right font-semibold">{one.test.ic.toFixed(3)}</dd>
                <dt className="text-muted">Variance explained</dt><dd className="num text-right font-semibold">{(one.test.r2 * 100).toFixed(1)}%</dd>
                <dt className="text-muted">Typical predicted move</dt><dd className="num text-right font-semibold">{one.test.mean_abs_pred_ticks.toFixed(1)} ticks ≈ {(one.test.mean_abs_pred_ticks / sig.meta.one_bp_in_ticks_test).toFixed(2)} bp</dd>
                <dt className="text-muted">Held-out days</dt><dd className="num text-right font-semibold">{sig.meta.test_days.length}</dd>
              </dl>
              <p className="mt-4 text-xs text-muted">A real, stable signal that is far smaller than a trading fee: useful for deciding where to quote, not a strategy on its own.</p>
            </Card>
          ) : null}
        </Section>
      ) : null}

      {exp ? (
        <Section id="market-making" title="Market making" lead="A passive quoting strategy against a simulator that models where our order sits in the queue. The result is a measured negative: the signal helps a lot, fees remove what is left.">
          {signalRows ? (
            <Card title="Equity over three test days, zero fees" note="Same strategy, three ways of using the signal.">
              <Bars
                ariaLabel="Equity by signal usage"
                fmt={usd}
                items={variants.map((v) => ({ label: v.name, value: pick(signalRows, v.key)?.totals.equity_usd ?? 0, color: v.color }))}
              />
            </Card>
          ) : null}
          {exp.fee ? (
            <Card title="The chosen variant against the maker fee" note="About 0.4 basis points of edge per dollar traded. Any fee above that turns it negative. Fee levels are assumptions, not verified.">
              <Lines
                ariaLabel="Equity against maker fee"
                fmt={usd}
                xLabel="maker fee, basis points (negative = rebate)"
                xFmt={fix(1)}
                series={[{ name: "equity", color: COLORS.blue, xs: exp.fee.map((r) => Number(r.label.split(" ")[2])), ys: exp.fee.map((r) => r.totals.equity_usd) }]}
              />
            </Card>
          ) : null}
          {markoutRows ? (
            <Card title="Where the price goes after we are filled" note="Ticks per lot, against us when negative. The strict variant is hurt at once and recovers over minutes.">
              <Lines
                ariaLabel="Markout by horizon"
                xLabels={horizonLabels}
                fmt={fix(1)}
                yLabel="ticks per lot"
                series={variants.map((v) => ({
                  name: v.name.replace("\n", " "),
                  color: v.color,
                  ys: pick(markoutRows, v.key === "signal on: strict entry (chosen)" ? "chosen: strict entry" : v.key)?.totals.markouts.map((m) => m.mean_ticks_by_lot) ?? [],
                }))}
              />
            </Card>
          ) : null}
          {tuneSeries.length ? (
            <Card title="Choosing the entry rule, train days only" note="Equity on the two training days. Stricter entry loses less; the best settings sit at about break-even.">
              <Lines ariaLabel="Training equity against entry tolerance" fmt={usd} xLabel="entry tolerance in ticks (more negative = stricter)" xFmt={(v) => String(v)} series={tuneSeries} />
            </Card>
          ) : null}
          {curves.length ? (
            <Card title="Equity through each test day, chosen variant" note="Hours into the day. Small, noisy, and positive on all three days; not statistically meaningful.">
              <Lines ariaLabel="Equity curves per test day" fmt={usd2} xLabel="hours into the day" xFmt={(v) => v.toFixed(0)} series={curves} />
            </Card>
          ) : null}
          {exp.latency ? (
            <Card title="Order delay" note="Fills fall steadily as orders get slower. Equity changes are within noise for a result this small.">
              <Bars
                ariaLabel="Equity by order latency"
                fmt={usd2}
                items={exp.latency.map((r) => ({ label: r.label.replace("latency ", "").replace(" ms", " ms\n") + `${r.totals.fills} fills`, value: r.totals.equity_usd, color: COLORS.blue }))}
              />
            </Card>
          ) : null}
          {headline ? (
            <Card wide title="Speed of the strategy step" note="Signal update, decision and order handling per quote update, data already in memory. Not a tick-to-trade figure.">
              <table className="num w-full text-sm">
                <thead className="text-left text-xs text-muted">
                  <tr><th className="pb-2 font-normal">Day</th><th className="pb-2 text-right font-normal">median</th><th className="pb-2 text-right font-normal">p99</th><th className="pb-2 text-right font-normal">p99.9</th><th className="pb-2 text-right font-normal">updates</th></tr>
                </thead>
                <tbody>
                  {headline.result.days.map((d) =>
                    d.decision_ns ? (
                      <tr key={d.file} className="border-t border-line">
                        <td className="py-2">{d.file.replace(".lobev", "")}</td>
                        <td className="text-right">{d.decision_ns.p50.toFixed(0)} ns</td>
                        <td className="text-right">{d.decision_ns.p99.toFixed(0)} ns</td>
                        <td className="text-right">{d.decision_ns.p999.toFixed(0)} ns</td>
                        <td className="text-right">{d.decision_ns.samples.toLocaleString("en-US")}</td>
                      </tr>
                    ) : null,
                  )}
                </tbody>
              </table>
            </Card>
          ) : null}
        </Section>
      ) : null}

      <section id="limits" className="card mt-16 scroll-mt-20 p-6">
        <h2 className="text-lg font-bold">Limits, stated plainly</h2>
        <ul className="mt-3 list-disc space-y-1.5 pl-5 text-sm text-muted">
          <li>Three test days, one instrument, one quiet month. Nothing here is statistically significant.</li>
          <li>The public history has only the best price level, so queue position is an approximation, and it is the largest assumption.</li>
          <li>Our orders never move the market in the replay.</li>
          <li>Fee levels are assumptions, not verified. Rebates are shown only for illustration.</li>
          <li>The strict variant's small profit comes from a bounce over minutes after fills, not from the one-second edge the signal was built for.</li>
          <li>Paper trading only. Raw market data is not redistributed; only these aggregate results are published, with Binance credited as the source.</li>
        </ul>
      </section>
    </main>
  );
}
