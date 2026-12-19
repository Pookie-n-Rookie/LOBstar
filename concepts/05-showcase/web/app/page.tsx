import Link from "next/link";
import { Ladder, Wordmark } from "@/components/Logo";
import { loadExperiments, loadSignal } from "@/lib/findings";

const parts = [
  ["01", "Order book", "A matching engine with price-time priority, tested against a simple reference book."],
  ["02", "Replay and latency", "Deterministic replay of recorded data with cycle-level timing, and a lock-free queue between threads."],
  ["03", "Signal research", "Order-book imbalance and flow features, scored only on days the model never saw."],
  ["04", "Market making", "A passive quoting strategy against a queue-aware exchange simulator, reported with its fees and limits."],
];

const usd = (v: number) => (v < 0 ? "−$" : "+$") + Math.abs(v).toLocaleString("en-US", { maximumFractionDigits: 0 });

export default function Home() {
  const sig = loadSignal();
  const exp = loadExperiments();
  const ic = sig?.horizons["1"]?.models["combined"]?.test?.ic;
  const rows = exp?.signal;
  const eq = (key: string) => rows?.find((r) => r.label === key)?.totals.equity_usd;
  const off = eq("signal off: always join the touch");
  const strict = eq("signal on: strict entry (chosen)");

  const tiles: [string, string, string][] = [];
  if (ic !== undefined) tiles.push([ic.toFixed(2), "rank correlation", "predicted vs real move after 1 s, on days never used for fitting"]);
  if (off !== undefined) tiles.push([usd(off), "signal off", "market maker over three test days, zero fees"]);
  if (strict !== undefined) tiles.push([usd(strict), "signal on, strict", "same days, same zero fees: small, and fees erase it"]);

  return (
    <main className="mx-auto max-w-6xl px-6 pt-16 pb-16">
      <section className="grid items-center gap-12 lg:grid-cols-[1.25fr_1fr]">
        <div>
          <p className="eyebrow text-accent">A low-latency trading engine lab</p>
          <h1 className="mt-5 text-[84px] leading-[0.95] sm:text-[112px]">
            <Wordmark />
          </h1>
          <p className="mt-6 text-2xl font-medium leading-snug tracking-tight">
            Built in C++. <span className="text-muted">Measured, not claimed.</span>
          </p>
          <p className="mt-5 max-w-xl text-base leading-relaxed text-muted">
            An order book, a replay engine, a signal study and a market maker, each checked against real recorded data. The C++ engine does the work; this
            page only displays it.
          </p>
          <div className="mt-8 flex flex-wrap gap-3">
            <Link href="/live" className="rounded-xl bg-accent px-6 py-3 text-sm font-semibold text-bg shadow-lg shadow-accent/20 transition hover:brightness-110">
              Open the live engine
            </Link>
            <Link href="/results" className="card px-6 py-3 text-sm font-semibold transition hover:border-line2">
              See the results
            </Link>
          </div>
        </div>
        <Ladder />
      </section>

      {tiles.length ? (
        <div className="mt-16 grid gap-3 sm:grid-cols-3">
          {tiles.map(([v, l, d]) => (
            <div key={l} className="card p-5">
              <div className="num mono text-3xl font-semibold">{v}</div>
              <div className="eyebrow mt-2 !text-ink/90">{l}</div>
              <p className="mt-1.5 text-xs leading-relaxed text-muted">{d}</p>
            </div>
          ))}
        </div>
      ) : null}

      <ul className="mt-3 grid gap-3 sm:grid-cols-2">
        {parts.map(([n, t, d]) => (
          <li key={t} className="card p-5">
            <div className="mono text-xs text-accent">{n}</div>
            <h2 className="mt-1.5 font-semibold">{t}</h2>
            <p className="mt-1 text-sm leading-relaxed text-muted">{d}</p>
          </li>
        ))}
      </ul>
      <p className="mt-10 text-xs leading-relaxed text-muted">
        The live view needs the engine running locally (see the project README); the results page reads the saved result files and works on its own. Market
        data: Binance public data, used for research only; raw files are not redistributed.
      </p>
    </main>
  );
}
