import Link from "next/link";

const parts = [
  ["Order book", "A matching engine with price-time priority, tested against a simple reference book."],
  ["Replay and latency", "Deterministic replay of recorded data with cycle-level timing, and a lock-free queue between threads."],
  ["Signal research", "Order-book imbalance and flow features, scored only on days the model never saw."],
  ["Market making", "A passive quoting strategy against a queue-aware exchange simulator, reported with its fees and limits."],
];

export default function Home() {
  return (
    <main className="mx-auto max-w-4xl px-6 py-14">
      <h1 className="text-4xl font-bold tracking-tight">LOBSTAR</h1>
      <p className="mt-3 max-w-2xl text-lg text-muted">
        A small, honest, measured trading-engine lab. A C++ engine does the work; this page only displays it.
      </p>
      <div className="mt-8 flex gap-4">
        <Link href="/live" className="rounded-md bg-accent px-5 py-2.5 text-sm font-semibold text-white">
          Live engine
        </Link>
        <Link href="/results" className="rounded-md border border-line px-5 py-2.5 text-sm font-semibold">
          Results
        </Link>
      </div>
      <ul className="mt-12 grid gap-4 sm:grid-cols-2">
        {parts.map(([t, d]) => (
          <li key={t} className="rounded-lg border border-line bg-panel p-5">
            <h2 className="font-semibold">{t}</h2>
            <p className="mt-1 text-sm text-muted">{d}</p>
          </li>
        ))}
      </ul>
      <p className="mt-10 text-sm text-muted">
        The live view needs the engine running locally (see the project README). The results page reads the saved results and works on its own.
        Market data: Binance public data, used for research only; raw files are not redistributed.
      </p>
    </main>
  );
}
