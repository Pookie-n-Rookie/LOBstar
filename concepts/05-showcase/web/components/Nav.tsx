"use client";
import Link from "next/link";
import { usePathname } from "next/navigation";

const links = [
  ["/live", "Live engine"],
  ["/results", "Results"],
] as const;

export default function Nav() {
  const path = usePathname();
  return (
    <nav className="sticky top-0 z-20 border-b border-line/80 bg-bg/70 backdrop-blur-xl">
      <div className="mx-auto flex h-14 max-w-[1500px] items-center gap-6 px-5">
        <Link href="/" className="flex items-center gap-2.5">
          <span aria-hidden className="grid h-7 w-7 place-items-center rounded-lg bg-accent/15 text-[13px] font-black text-accent ring-1 ring-accent/30">
            L
          </span>
          <span className="text-[15px] font-bold tracking-[0.18em]">LOBSTAR</span>
        </Link>
        <div className="flex items-center gap-1">
          {links.map(([href, label]) => {
            const on = path === href;
            return (
              <Link
                key={href}
                href={href}
                aria-current={on ? "page" : undefined}
                className={`rounded-lg px-3 py-1.5 text-sm transition-colors ${on ? "bg-ink/10 font-semibold text-ink" : "text-muted hover:bg-ink/5 hover:text-ink"}`}
              >
                {label}
              </Link>
            );
          })}
        </div>
        <span className="ml-auto hidden text-xs text-muted sm:block">paper trading only · recorded public data</span>
      </div>
    </nav>
  );
}
