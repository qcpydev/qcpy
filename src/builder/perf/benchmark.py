"""
Gate Insertion Benchmark: qcpy vs Qiskit -- Pauli-X / CNOT / Hadamard mix
===========================================================================
Each Grover-style iteration i inserts, on a register that is walked across:
    q = i % qubits,  t = (q + 1) % qubits
    H(q) -> X(q) -> CNOT(q, t)
so total insertions = 3 * optimal_iterations * num_circuits.

Reporting: every trial's raw time is kept, and best / median / mean / worst
are all printed. Latency and throughput are derived from the MEDIAN trial
(labelled in the output), with the best-to-worst range shown on the graph,
so no column silently uses a different statistic from the others.

Timing hygiene: untimed warmup trials are discarded, circuits are torn down
and GC'd between trials outside the timer, and GC is disabled while timing.

Usage:
    python benchmark.py --qubit-min 2 --qubit-max 15 --trials 5 --warmup 1

Profiling copy: driven by `make flame` in qcpy/src/builder (see perf/flamegraphs.py).
Adds --qcpy-only so Qiskit samples don't dominate the flame graphs.
"""

import argparse
import gc
import math
import statistics
import time
from dataclasses import dataclass
from qcpy import quantumcircuit

try:
    from qiskit import QuantumCircuit as QiskitCircuit
except ImportError:
    QiskitCircuit = None

QCPY_AVAILABLE = True

GATES_PER_ITERATION = 3  # H, X, CNOT
MIN_PLAUSIBLE_US_PER_GATE = (
    0.01  # 10 ns: below this a Python-level call can't be covered
)


def optimal_iterations(n_qubits: int) -> int:
    """Standard Grover iteration count: floor(pi/4 * sqrt(N))."""
    n_states = 2**n_qubits
    return max(1, math.floor((math.pi / 4) * math.sqrt(n_states)))


def timed_trials(build, insert, trials: int, warmup: int) -> list[float]:
    """Run `warmup + trials` rounds; time only `insert(qcs)`; drop warmup rounds."""
    times = []
    for trial in range(warmup + trials):
        qcs = build()
        gc.disable()
        try:
            start = time.perf_counter()
            insert(qcs)
            elapsed = time.perf_counter() - start
        finally:
            gc.enable()
        del qcs  # teardown happens here, outside the timer
        gc.collect()
        if trial >= warmup:
            times.append(elapsed)
    return times


def time_qcpy_insertion(
    qubits, num_circuits, iterations, trials, warmup
) -> list[float]:
    def build():
        return [quantumcircuit(qubits=qubits) for _ in range(num_circuits)]

    def insert(qcs):
        for i in range(iterations):
            q = i % qubits
            t = (q + 1) % qubits
            for qc in qcs:
                qc.h([q])
                qc.x([q])
                qc.cx(q, t)

    return timed_trials(build, insert, trials, warmup)


def time_qiskit_insertion(
    qubits, num_circuits, iterations, trials, warmup
) -> list[float]:
    def build():
        return [QiskitCircuit(qubits) for _ in range(num_circuits)]

    def insert(qcs):
        for i in range(iterations):
            q = i % qubits
            t = (q + 1) % qubits
            for qc in qcs:
                qc.h(q)
                qc.x(q)
                qc.cx(q, t)

    return timed_trials(build, insert, trials, warmup)


@dataclass
class BenchResult:
    backend: str
    qubits: int
    total_insertions: int
    times: list[float]  # raw per-trial seconds

    @property
    def best(self):
        return min(self.times)

    @property
    def median(self):
        return statistics.median(self.times)

    @property
    def mean(self):
        return statistics.mean(self.times)

    @property
    def worst(self):
        return max(self.times)

    def latency_us(self, stat: str) -> float:
        return getattr(self, stat) / self.total_insertions * 1e6

    def gates_per_sec(self, stat: str) -> float:
        return self.total_insertions / getattr(self, stat)


def report(r: BenchResult):
    print(
        f"[{r.backend:<6}] qubits={r.qubits:>3}  inserts={r.total_insertions:>7,}  "
        f"best={r.best*1e3:9.4f}  median={r.median*1e3:9.4f}  mean={r.mean*1e3:9.4f}  "
        f"worst={r.worst*1e3:9.4f} ms  |  "
        f"latency(median)={r.latency_us('median'):8.4f} us/gate  "
        f"throughput(median)={r.gates_per_sec('median'):13.1f} gates/s"
    )


def run_sweep(
    qubit_min, qubit_max, num_circuits, trials, warmup, qcpy_only=False
) -> list[BenchResult]:
    if qubit_min < 2:
        raise ValueError("--qubit-min must be >= 2 (CNOT needs two distinct qubits)")
    results = []
    warned = False
    for qubits in range(qubit_min, qubit_max + 1):
        iterations = optimal_iterations(qubits)
        total = iterations * GATES_PER_ITERATION * num_circuits

        runs = [] if qcpy_only else [("qiskit", time_qiskit_insertion)]
        if QCPY_AVAILABLE:
            runs.append(("qcpy", time_qcpy_insertion))

        for name, fn in runs:
            r = BenchResult(
                name,
                qubits,
                total,
                fn(qubits, num_circuits, iterations, trials, warmup),
            )
            results.append(r)
            report(r)
            if not warned and r.latency_us("best") < MIN_PLAUSIBLE_US_PER_GATE:
                warned = True
                print(
                    f"  !! {name}: {r.latency_us('best')*1e3:.3f} ns/gate is below what a Python-level "
                    f"call can cost -- the timed region probably isn't covering all {total:,} inserts."
                )
        if QCPY_AVAILABLE and not qcpy_only:
            qiskit_r, qcpy_r = results[-2], results[-1]
            print(
                f"  qcpy speedup (median): {qiskit_r.median / qcpy_r.median:.2f}x vs qiskit"
            )
        print("=" * 85)
    return results


def plot_results(results: list[BenchResult], out_path: str):
    import matplotlib.pyplot as plt

    colors = {"qiskit": "tab:blue", "qcpy": "tab:red"}
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12, 5))

    for backend in sorted(set(r.backend for r in results)):
        subset = sorted(
            [r for r in results if r.backend == backend], key=lambda r: r.qubits
        )
        qs = [r.qubits for r in subset]
        c = colors.get(backend)

        ax1.plot(
            qs,
            [r.latency_us("median") for r in subset],
            "-o",
            label=f"{backend} (median)",
            color=c,
        )
        ax1.fill_between(
            qs,
            [r.latency_us("best") for r in subset],
            [r.latency_us("worst") for r in subset],
            alpha=0.2,
            color=c,
        )

        ax2.plot(
            qs,
            [r.gates_per_sec("median") for r in subset],
            "-o",
            label=f"{backend} (median)",
            color=c,
        )
        ax2.fill_between(
            qs,
            [r.gates_per_sec("worst") for r in subset],
            [r.gates_per_sec("best") for r in subset],
            alpha=0.2,
            color=c,
        )

    ax1.set_xlabel("Qubits")
    ax1.set_ylabel("Latency (us/gate)")
    ax1.set_title("X / CNOT / H insertion latency (band = best..worst trial)")
    ax1.legend()
    ax1.grid(True, alpha=0.3)

    ax2.set_xlabel("Qubits")
    ax2.set_ylabel("Throughput (gates/sec)")
    ax2.set_title("X / CNOT / H insertion throughput (band = worst..best trial)")
    ax2.legend()
    ax2.grid(True, alpha=0.3)

    fig.tight_layout()
    fig.savefig(out_path, dpi=150)
    print(f"\nSaved graph to {out_path}")


def main():
    parser = argparse.ArgumentParser(
        description="Benchmark Pauli-X / CNOT / Hadamard insertion: qcpy vs Qiskit, swept over qubit count"
    )
    parser.add_argument("--qubit-min", type=int, default=2)
    parser.add_argument("--qubit-max", type=int, default=32)
    parser.add_argument("--num-circuits", type=int, default=100)
    parser.add_argument("--trials", type=int, default=5)
    parser.add_argument("--warmup", type=int, default=1)
    parser.add_argument(
        "--out", type=str, default="qcpy_pauli_cnot_hadamard_benchmark.png"
    )
    parser.add_argument("--no-plot", action="store_true")
    parser.add_argument(
        "--qcpy-only",
        action="store_true",
        help="skip Qiskit, so the profile only covers qcpy",
    )
    args = parser.parse_args()

    if not args.qcpy_only and QiskitCircuit is None:
        parser.error("qiskit is not installed; pass --qcpy-only")

    if not QCPY_AVAILABLE:
        print(
            "Warning: could not import qcpy -- running Qiskit-only. "
            "Fix the `from qcpy import quantumcircuit` import at the top if needed.\n"
        )

    results = run_sweep(
        args.qubit_min,
        args.qubit_max,
        args.num_circuits,
        args.trials,
        args.warmup,
        qcpy_only=args.qcpy_only,
    )

    if not args.no_plot:
        plot_results(results, args.out)


if __name__ == "__main__":
    main()
