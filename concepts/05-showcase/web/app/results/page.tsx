import ResultsView from "@/components/ResultsView";
import { loadExperiments, loadSignal, slimExperiments } from "@/lib/findings";

export const metadata = { title: "LOBSTAR · Results" };

export default function Results() {
  const exp = loadExperiments();
  return <ResultsView sig={loadSignal()} exp={exp ? slimExperiments(exp) : null} />;
}
