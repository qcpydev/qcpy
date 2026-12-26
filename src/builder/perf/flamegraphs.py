"""
Split one `perf record` of the whole qcpy process tree into flame graphs.

Input is the output of `stackcollapse-perf.pl --tid`, where every stack starts
with a "comm-pid/tid" frame. From it this writes, under OUT_DIR:

    all.svg                              every process, one tower per process
    processes/<comm>-<pid>.svg           one per process, its threads merged
    threads/<comm>-<pid>/<entry function>-<tid>.svg  one per thread
    index.html                           links to all of the above

Usage (normally run by `make flame`):
    python flamegraphs.py STACKS.folded OUT_DIR --flamegraph /path/to/flamegraph.pl
"""

import argparse
import html
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

# "comm-pid/tid"; comm itself may contain '-', so anchor on the trailing ids
PREFIX_RE = re.compile(r"^(?P<comm>.*)-(?P<pid>\d+|\?)/(?P<tid>\d+)$")


def safe(name: str) -> str:
    return re.sub(r"[^A-Za-z0-9_.+-]", "_", name) or "unnamed"


def entry_function(counter: Counter) -> str:
    """The function a thread runs, e.g. qlog_thread_pool_worker. Every qcpy_core
    thread has the same comm, so this is what tells them apart."""
    entries = Counter()
    for stack, count in counter.items():
        frames = stack.split(";")
        if not frames[0].startswith("[libc"):
            continue
        for frame in frames:
            if frame.startswith(("entry_", "asm_", "ret_from_")):
                break  # reached the kernel without a named user function
            if not frame.startswith(("[", "_", "std::")):
                entries[frame.split("::")[-1]] += count
                break
    return entries.most_common(1)[0][0] if entries else ""


def parse(folded: Path):
    """Yield (comm, pid, tid, rest_of_stack, count) per folded line."""
    with folded.open() as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                continue
            stack, _, count = line.rpartition(" ")
            first, _, rest = stack.partition(";")
            m = PREFIX_RE.match(first)
            if not m or not count.isdigit():
                continue
            yield m["comm"], m["pid"], m["tid"], rest, int(count)


def render(lines: list[str], svg: Path, flamegraph: str, title: str, subtitle: str):
    svg.parent.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        [
            flamegraph,
            "--title",
            title,
            "--subtitle",
            subtitle,
            "--countname",
            "samples",
            "--hash",
        ],
        input="\n".join(lines) + "\n",
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        sys.exit(f"flamegraph.pl failed for {svg}:\n{result.stderr}")
    svg.write_text(result.stdout)


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("folded", type=Path)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--flamegraph", required=True, help="path to flamegraph.pl")
    ap.add_argument(
        "--min-samples",
        type=int,
        default=1,
        help="skip threads with fewer samples than this (default 1)",
    )
    args = ap.parse_args()

    # pid -> tid -> Counter(stack -> samples); names counted per tid / pid
    stacks = defaultdict(lambda: defaultdict(Counter))
    thread_names = defaultdict(Counter)  # (pid, tid) -> Counter(comm)
    for comm, pid, tid, rest, count in parse(args.folded):
        stacks[pid][tid][rest] += count
        thread_names[(pid, tid)][comm] += count

    if not stacks:
        sys.exit(f"no samples found in {args.folded}")

    def thread_name(pid, tid):
        return thread_names[(pid, tid)].most_common(1)[0][0]

    def process_name(pid):
        # A forked child keeps its parent's comm until it execs, so prefer the
        # main thread's most frequent name, which is the exec'd binary.
        if (pid, pid) in thread_names:
            return thread_name(pid, pid)
        merged = Counter()
        for (p, _), names in thread_names.items():
            if p == pid:
                merged.update(names)
        return merged.most_common(1)[0][0]

    def total(counter):
        return sum(counter.values())

    out = args.out_dir
    fg = args.flamegraph
    index = []  # (process label, process svg, samples, [(thread label, svg, samples)])
    all_lines = []

    for pid in sorted(stacks, key=lambda p: -sum(total(c) for c in stacks[p].values())):
        pname = process_name(pid)
        plabel = f"{pname}-{pid}"
        proc_counter = Counter()
        threads = []

        for tid, counter in sorted(stacks[pid].items(), key=lambda kv: -total(kv[1])):
            n = total(counter)
            proc_counter.update(counter)
            tname = entry_function(counter) or thread_name(pid, tid)
            for stack, c in counter.items():
                all_lines.append(f"{plabel};{tname}-{tid};{stack} {c}")
            if n < args.min_samples:
                continue
            tsvg = out / "threads" / safe(plabel) / f"{safe(tname)}-{tid}.svg"
            render(
                [f"{s} {c}" for s, c in counter.items()],
                tsvg,
                fg,
                f"{tname} (tid {tid})",
                f"process {plabel} - {n} samples",
            )
            threads.append((f"{tname}-{tid}", tsvg, n))

        psvg = out / "processes" / f"{safe(plabel)}.svg"
        n = total(proc_counter)
        render(
            [f"{s} {c}" for s, c in proc_counter.items()],
            psvg,
            fg,
            f"{pname} (pid {pid})",
            f"{len(stacks[pid])} threads merged - {n} samples",
        )
        index.append((plabel, psvg, n, threads))

    grand = sum(p[2] for p in index)
    render(
        all_lines,
        out / "all.svg",
        fg,
        "qcpy process tree",
        f"{len(index)} processes - {grand} samples - root frames are process, then thread",
    )

    # index.html
    def link(path, text):
        return f'<a href="{html.escape(str(path.relative_to(out)))}">{html.escape(text)}</a>'

    rows = [
        f"<h1>qcpy perf flame graphs</h1><p>{link(out / 'all.svg', 'all.svg')} "
        f"- whole process tree, {grand} samples</p>"
    ]
    for plabel, psvg, n, threads in index:
        rows.append(
            f"<h2>{link(psvg, plabel)} <small>{n} samples, "
            f"{100 * n / grand:.1f}%</small></h2><ul>"
        )
        for tlabel, tsvg, tn in threads:
            rows.append(f"<li>{link(tsvg, tlabel)} - {tn} samples</li>")
        rows.append("</ul>")
    (out / "index.html").write_text(
        "<!DOCTYPE html><meta charset=utf-8><title>qcpy perf</title>"
        "<style>body{font-family:sans-serif;margin:2em}small{color:#666}</style>"
        + "\n".join(rows)
        + "\n"
    )

    nthreads = sum(len(p[3]) for p in index)
    print(f"wrote {len(index)} process + {nthreads} thread flame graphs to {out}/")
    for plabel, _, n, threads in index:
        print(f"  {plabel:<28} {n:>7} samples  {len(threads):>3} threads")
    print(f"open {out / 'index.html'}")


if __name__ == "__main__":
    main()
