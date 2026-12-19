import type { ReactNode } from "react";

export function Panel({ title, note, children, className = "" }: { title: string; note?: string; children: ReactNode; className?: string }) {
  return (
    <section className={`flex min-h-0 flex-col overflow-hidden rounded-lg border border-line bg-panel ${className}`}>
      <header className="flex items-baseline justify-between px-4 pt-3 pb-2">
        <h2 className="text-[13px] font-semibold tracking-wide text-ink">{title}</h2>
        {note ? <span className="text-xs text-muted">{note}</span> : null}
      </header>
      <div className="min-h-0 flex-1">{children}</div>
    </section>
  );
}

export function Stat({ label, value, tone }: { label: string; value: string; tone?: "buy" | "sell" }) {
  const color = tone === "buy" ? "text-buy" : tone === "sell" ? "text-sell" : "text-ink";
  return (
    <div className="min-w-0">
      <div className="text-[11px] uppercase tracking-wider text-muted">{label}</div>
      <div className={`num truncate text-lg font-semibold ${color}`}>{value}</div>
    </div>
  );
}
