"use client";
import Link from "next/link";
import { usePathname } from "next/navigation";
import { Mark, Wordmark } from "./Logo";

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
          <Mark size={30} />
          <Wordmark className="text-[19px]" />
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
