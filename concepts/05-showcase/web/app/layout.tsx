import type { Metadata } from "next";
import Link from "next/link";
import "./globals.css";

export const metadata: Metadata = {
  title: "LOBSTAR",
  description: "A small, honest, measured trading-engine lab: live engine view and results.",
};

export default function RootLayout({ children }: { children: React.ReactNode }) {
  return (
    <html lang="en">
      <body className="min-h-screen antialiased">
        <nav className="flex h-14 items-center gap-6 border-b border-line bg-panel px-5">
          <Link href="/" className="text-base font-bold tracking-wide">
            LOBSTAR
          </Link>
          <Link href="/live" className="text-sm text-muted hover:text-ink">
            Live engine
          </Link>
          <Link href="/results" className="text-sm text-muted hover:text-ink">
            Results
          </Link>
          <span className="ml-auto text-xs text-muted">paper trading only · recorded public data</span>
        </nav>
        {children}
      </body>
    </html>
  );
}
