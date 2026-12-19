// Reads the result files written by concepts 03 and 04. Runs at build time on the server only.
import fs from "node:fs";
import path from "node:path";

const concepts = path.resolve(process.cwd(), "..", "..");

function readJson<T>(...parts: string[]): T | null {
  const p = path.join(concepts, ...parts);
  if (!fs.existsSync(p)) return null;
  return JSON.parse(fs.readFileSync(p, "utf8")) as T;
}

export type ModelTest = { ic: number; r2: number; hit_rate: number; mean_abs_pred_ticks: number };
export type SignalResults = {
  horizons: Record<string, { models: Record<string, { test?: ModelTest; test_by_day?: (ModelTest & { day: string })[] }> }>;
  imbalance_profile: { horizon_s: number; buckets: { lo: number; hi: number; rows: number; mean_move_ticks: number; sem: number }[] };
  meta: { symbol: string; source: string; train_days: string[]; test_days: string[]; one_bp_in_ticks_test: number };
};

export type Markout = { horizon_s: number; fills: number; lots: number; mean_ticks: number; mean_ticks_by_lot: number };
export type Totals = {
  equity_usd: number; spread_usd: number; inventory_usd: number; fees_usd: number; fills: number;
  max_drawdown_usd: number; days_positive: number; days: number; markouts: Markout[]; markout_usd: number[];
  liquidation_cost_usd: number;
};
export type DayRes = {
  file: string; equity_usd: number; spread_usd: number; inventory_usd: number; fills: number; max_drawdown_usd: number;
  max_abs_position_btc: number; decision_ns?: { samples: number; p50: number; p90: number; p99: number; p999: number; max: number };
  equity_curve?: [number, number, number][];
};
export type Row = { label: string; days: string[]; args: string[]; totals: Totals; result: { days: DayRes[] } };
export type Experiments = Record<string, Row[]>;

export const loadSignal = () => readJson<SignalResults>("03-signal-research", "findings", "results.json");
export const loadExperiments = () => readJson<Experiments>("04-market-making", "findings", "experiments.json");
