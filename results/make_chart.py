import csv, matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
rows = list(csv.DictReader(open("results/benchmark_results.csv")))
C1, C2, TXT, SEC = "#257de0", "#f47230", "#191919", "#666666"
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 9, "axes.edgecolor": "#bbbbbb", "axes.labelcolor": TXT,
                     "xtick.color": SEC, "ytick.color": SEC})
def series(exp, algo, key):
    r = [x for x in rows if x["experiment"] == exp and x["algorithm"] == algo]
    return [float(x[key]) for x in r], [float(x["mean_ms"]) for x in r]
def style(ax):
    ax.spines[["top", "right"]].set_visible(False)
    ax.grid(True, which="major", color="#e6e6e6", linewidth=0.8)
    ax.set_axisbelow(True)
fig, axes = plt.subplots(1, 2, figsize=(9.6, 3.6), dpi=220)
for ax, exp, key, xlabel, title in [(axes[0], "A", "rooms", "Rooms (R), 12 months of history", "Experiment A: grow the business"),
                                    (axes[1], "B", "transactions", "Transactions (T), 1,260 rooms", "Experiment B: grow the history")]:
    x1, y1 = series(exp, "nested", key); x2, y2 = series(exp, "single_pass_binary", key)
    ax.plot(x1, y1, color=C1, linewidth=2, marker="o", markersize=6, markeredgecolor="white", markeredgewidth=1.2, label="A1 nested loops")
    ax.plot(x2, y2, color=C2, linewidth=2, marker="s", markersize=6, markeredgecolor="white", markeredgewidth=1.2, label="A2 single pass + binary search")
    ax.set_xscale("log"); ax.set_yscale("log")
    ax.set_xlabel(xlabel); ax.set_ylabel("Mean time per report (ms, log scale)")
    ax.set_title(title, fontsize=10, color=TXT, loc="left")
    style(ax)
    ax.annotate("A1", (x1[-1], y1[-1]), xytext=(6, 0), textcoords="offset points", color=TXT, va="center", fontsize=9, fontweight="bold")
    ax.annotate("A2", (x2[-1], y2[-1]), xytext=(6, 0), textcoords="offset points", color=TXT, va="center", fontsize=9, fontweight="bold")
    ax.annotate(f"{y1[-1]/y2[-1]:.0f}x faster", (x2[-1], (y1[-1]*y2[-1])**0.5), xytext=(-4, 0), textcoords="offset points",
                ha="right", va="center", fontsize=8.5, color=SEC)
    ax.set_xlim(left=min(x1) / 1.3, right=max(x1) * 1.6)
    from matplotlib.ticker import NullFormatter, FixedLocator, FixedFormatter, NullLocator
    ax.xaxis.set_minor_locator(NullLocator()); ax.xaxis.set_minor_formatter(NullFormatter())
    ax.xaxis.set_major_locator(FixedLocator(x1)); ax.xaxis.set_major_formatter(FixedFormatter([f"{int(v):,}" for v in x1]))
h, l = axes[0].get_legend_handles_labels()
fig.legend(h, l, loc="upper center", ncol=2, frameon=False, bbox_to_anchor=(0.5, 1.03))
plt.tight_layout(rect=(0, 0, 1, 0.93))
plt.savefig("results/fig_timing.png", bbox_inches="tight")
print("ok")
