"""plot.py - turn results CSVs into report graphs + a summary table.

    python plot.py results/results.csv
    python plot.py results/1laptop.csv results/3laptops.csv   # compare setups

Each CSV file is one "setup" (named after the file). Repeated runs are
reduced to their median. Speedup uses the serial time from the same file.
Outputs PNGs and summary.csv next to the first CSV.
"""
import csv
import sys
from collections import defaultdict
from pathlib import Path
from statistics import median

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

# Categorical slots, fixed order (validated palette): blue, orange, aqua, yellow,
# magenta, green, violet, red. Series take slots in order and keep them.
SERIES = ["#257de0", "#f47230", "#00b894", "#f2a600",
          "#ee7fac", "#008a17", "#6a4ce2", "#ec4647"]
INK, INK2, GRID = "#191919", "#666666", "#e5e5e5"
MODE_NAME = {"mpi_blocking": "blocking", "mpi_nonblocking": "non-blocking"}

plt.rcParams.update({
    "figure.dpi": 150, "savefig.dpi": 150, "font.size": 10,
    "axes.edgecolor": INK2, "axes.labelcolor": INK2, "axes.titlecolor": INK,
    "xtick.color": INK2, "ytick.color": INK2, "axes.grid": True,
    "grid.color": GRID, "grid.linewidth": 0.8, "axes.axisbelow": True,
    "axes.spines.top": False, "axes.spines.right": False,
    "lines.linewidth": 2, "lines.markersize": 6, "legend.frameon": False,
    "legend.labelcolor": INK2,
})


def load(paths):
    """-> {(setup, label, version, N, procs): {field: median}}, plus hosts."""
    raw = defaultdict(lambda: defaultdict(list))
    hosts = {}
    for p in paths:
        setup = Path(p).stem
        with open(p, newline="") as f:
            for r in csv.DictReader(f):
                key = (setup, r["label"], r["version"], int(r["N"]), int(r["procs"]))
                for fld in ("total_s", "compute_s", "comm_s", "comm_avg_s"):
                    raw[key][fld].append(float(r[fld]))
                hosts[key] = max(hosts.get(key, 1), int(r["hosts"]))
    return {k: {f: median(v) for f, v in d.items()} for k, d in raw.items()}, hosts


def series_list(data, label):
    """Ordered list of (setup, version) series for this experiment."""
    seen = []
    for (s, l, v, _, _) in sorted(data):
        if l == label and v != "serial" and (s, v) not in seen:
            seen.append((s, v))
    return seen


def series_name(s, v, multi_setup):
    return f"{s} · {MODE_NAME.get(v, v)}" if multi_setup else MODE_NAME.get(v, v)


def strong_plots(data, outdir):
    sizes = sorted({k[3] for k in data if k[1] == "strong"})
    series = series_list(data, "strong")
    if not sizes or not series:
        return []
    multi = len({s for s, _ in series}) > 1
    rows = []

    figs = {name: plt.subplots(1, len(sizes), figsize=(4.2 * len(sizes), 3.6),
                               squeeze=False)
            for name in ("speedup", "efficiency", "comm_fraction")}

    for col, N in enumerate(sizes):
        for idx, (s, v) in enumerate(series):
            base = data.get((s, "strong", "serial", N, 1))
            pts = sorted((k[4], d) for k, d in data.items()
                         if k[:4] == (s, "strong", v, N))
            if not pts:
                continue
            P = [p for p, _ in pts]
            T = [d["total_s"] for _, d in pts]
            frac = [d["comm_avg_s"] / d["total_s"] * 100 for _, d in pts]
            kw = dict(color=SERIES[idx], marker="o",
                      label=series_name(s, v, multi))
            if base:
                sp = [base["total_s"] / t for t in T]
                eff = [x / p * 100 for x, p in zip(sp, P)]
                figs["speedup"][1][0][col].plot(P, sp, **kw)
                figs["efficiency"][1][0][col].plot(P, eff, **kw)
            else:
                sp = eff = [float("nan")] * len(P)
            figs["comm_fraction"][1][0][col].plot(P, frac, **kw)
            for (p, d), a, e, fr in zip(pts, sp, eff, frac):
                rows.append([s, "strong", MODE_NAME.get(v, v), N, p,
                             f"{d['total_s']:.4f}", f"{d['compute_s']:.4f}",
                             f"{d['comm_s']:.4f}", f"{a:.2f}", f"{e:.1f}", f"{fr:.1f}"])

        allP = sorted({k[4] for k in data if k[1] == "strong" and k[3] == N
                       and k[2] != "serial"})
        ax = figs["speedup"][1][0][col]
        ax.plot(allP, allP, color=INK2, lw=1, ls="--", label="ideal")
        for name, ylabel in (("speedup", "speedup  T(serial) / T(P)"),
                             ("efficiency", "efficiency  (%)"),
                             ("comm_fraction", "communication share of time (%)")):
            ax = figs[name][1][0][col]
            ax.set_title(f"{N} × {N} board", fontsize=10)
            ax.set_xlabel("processes P")
            ax.set_xticks(allP)
            if col == 0:
                ax.set_ylabel(ylabel)
            if name != "speedup":
                ax.set_ylim(bottom=0)
            if name == "efficiency":
                ax.axhline(100, color=INK2, lw=1, ls="--")

    titles = {"speedup": "Strong scaling: speedup",
              "efficiency": "Strong scaling: parallel efficiency",
              "comm_fraction": "Share of run time spent communicating"}
    out = []
    for name, (fig, axes) in figs.items():
        fig.suptitle(titles[name], color=INK, x=0.01, ha="left")
        axes[0][-1].legend(loc="best")
        fig.tight_layout()
        path = outdir / f"strong_{name}.png"
        fig.savefig(path)
        plt.close(fig)
        out.append(path)

    # Compute vs communication breakdown, biggest N, blocking, per setup
    N = sizes[-1]
    setups = [s for s, v in series if v == "mpi_blocking"]
    if setups:
        fig, axes = plt.subplots(1, len(setups), figsize=(4.6 * len(setups), 3.6),
                                 squeeze=False)
        for ax, s in zip(axes[0], setups):
            pts = sorted((k[4], d) for k, d in data.items()
                         if k[:4] == (s, "strong", "mpi_blocking", N))
            x = range(len(pts))
            comp = [d["compute_s"] for _, d in pts]
            comm = [d["comm_s"] for _, d in pts]
            ax.bar(x, comp, width=0.6, color=SERIES[0], label="compute",
                   edgecolor="white", linewidth=2)
            ax.bar(x, comm, width=0.6, bottom=comp, color=SERIES[1],
                   label="communication", edgecolor="white", linewidth=2)
            ax.set_xticks(list(x), [str(p) for p, _ in pts])
            ax.set_xlabel("processes P")
            ax.set_ylabel("seconds (slowest process)")
            ax.set_title(f"{s}: {N} × {N}, blocking" if multi else
                         f"{N} × {N}, blocking", fontsize=10)
            ax.grid(axis="x", visible=False)
        axes[0][-1].legend(loc="best")
        fig.suptitle("Where the time goes: compute vs communication",
                     color=INK, x=0.01, ha="left")
        fig.tight_layout()
        path = outdir / "strong_breakdown.png"
        fig.savefig(path)
        plt.close(fig)
        out.append(path)
    return out, rows


def weak_plots(data, outdir):
    series = series_list(data, "weak")
    if not series:
        return [], []
    multi = len({s for s, _ in series}) > 1
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(9, 3.6))
    rows, allP = [], set()
    for idx, (s, v) in enumerate(series):
        pts = sorted((k[4], k[3], d) for k, d in data.items()
                     if k[:3] == (s, "weak", v))
        if not pts:
            continue
        P = [p for p, _, _ in pts]
        allP.update(P)
        T = [d["total_s"] for _, _, d in pts]
        eff = [T[0] / t * 100 for t in T]
        kw = dict(color=SERIES[idx], marker="o", label=series_name(s, v, multi))
        a1.plot(P, T, **kw)
        a2.plot(P, eff, **kw)
        for (p, n, d), e in zip(pts, eff):
            rows.append([s, "weak", MODE_NAME.get(v, v), n, p, f"{d['total_s']:.4f}",
                         f"{d['compute_s']:.4f}", f"{d['comm_s']:.4f}", "", f"{e:.1f}",
                         f"{d['comm_avg_s'] / d['total_s'] * 100:.1f}"])
    for ax in (a1, a2):
        ax.set_xlabel("processes P  (board grows so each has the same work)")
        ax.set_xticks(sorted(allP))
        ax.set_ylim(bottom=0)
    a1.set_ylabel("run time (s)")
    a2.set_ylabel("weak efficiency  T(1) / T(P)  (%)")
    a2.axhline(100, color=INK2, lw=1, ls="--")
    a2.legend(loc="best")
    fig.suptitle("Weak scaling", color=INK, x=0.01, ha="left")
    fig.tight_layout()
    path = outdir / "weak_scaling.png"
    fig.savefig(path)
    plt.close(fig)
    return [path], rows


def main():
    paths = sys.argv[1:] or ["results/results.csv"]
    data, _ = load(paths)
    outdir = Path(paths[0]).parent
    out, rows = strong_plots(data, outdir) or ([], [])
    o2, r2 = weak_plots(data, outdir)
    out += o2
    rows += r2
    with open(outdir / "summary.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["setup", "experiment", "mode", "N", "procs", "total_s",
                    "compute_s", "comm_s", "speedup", "efficiency_pct",
                    "comm_share_pct"])
        w.writerows(rows)
    for p in out + [outdir / "summary.csv"]:
        print("wrote", p)


if __name__ == "__main__":
    main()
