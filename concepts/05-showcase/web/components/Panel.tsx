import type { ReactNode } from "react";

export function Panel({ title, note, children, className = "" }: { title: string; note?: string; children: ReactNode; className?: string }) {
  return (
    <section className={`card flex min-h-0 flex-col overflow-hidden ${className}`}>
      <header className="flex items-baseline justify-between gap-3 px-4 pt-3.5 pb-1.5">
        <h2 className="eyebrow !text-ink/90">{title}</h2>
        {note ? <span className="truncate text-[11px] text-muted">{note}</span> : null}
      </header>
      <div className="min-h-0 flex-1">{children}</div>
    </section>
  );
}

export function Stat({ label, value, tone, big }: { label: string; value: string; tone?: "buy" | "sell"; big?: boolean }) {
  const color = tone === "buy" ? "text-buy" : tone === "sell" ? "text-sell" : "text-ink";
  return (
    <div className="min-w-0">
      <div className="eyebrow !text-[10px]">{label}</div>
      <div className={`num mono truncate font-semibold ${big ? "text-[28px] leading-9" : "text-[17px] leading-7"} ${color}`}>{value}</div>
    </div>
  );
}
