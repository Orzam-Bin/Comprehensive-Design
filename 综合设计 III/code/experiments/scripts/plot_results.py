"""把 run_experiments.py 产出的 CSV 画成图（PNG）。

配色取自数据可视化规范的参考调色板前三槽位
（blue / orange / aqua）——这三个槽位是唯一通过 all-pairs 色盲校验的组合，
正好对应本实验的三种算法。三种算法在全部 5 张图里用同一组颜色，
所以颜色始终指向同一个实体，换了图也不用重新建立映射。

aqua (#1baf7a) 在浅色背景上的对比度 2.74:1，低于 3:1，
按规范触发 relief 规则：所以每张图的柱子都直接标了数值，
对应的 CSV 也在 code/experiments/results/ 下，不依赖颜色也能读出全部信息。

用法：
    python3 plot_results.py
"""

import csv
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RESULTS = os.path.join(ROOT, "results")
FIGDIR = os.path.join(ROOT, "figures")

# ---- 调色板（规范参考实例，浅色模式）----
SERIES = {
    "random":    "#2a78d6",   # 槽位 1 blue
    "cluster":   "#eb6834",   # 槽位 2 orange
    "quadratic": "#1baf7a",   # 槽位 3 aqua
}
ALGO_LABEL = {"random": "随机布局", "cluster": "聚类驱动", "quadratic": "二次方程"}
ALGO_ORDER = ["random", "quadratic", "cluster"]

SURFACE   = "#fcfcfb"
INK       = "#0b0b0b"
INK_2     = "#52514e"
MUTED     = "#898781"
GRID      = "#e1e0d9"
BASELINE  = "#c3c2b7"

DATASET_ORDER = ["thin1", "adaptec1", "adaptec4"]
DATASET_SIZE = {
    "thin1": "4 单元 / 2 网络",
    "adaptec1": "211k 单元 / 221k 网络",
    "adaptec4": "496k 单元 / 516k 网络",
}

plt.rcParams.update({
    "font.sans-serif": ["Noto Sans CJK JP", "DejaVu Sans"],
    "axes.unicode_minus": False,
    "figure.facecolor": SURFACE,
    "axes.facecolor": SURFACE,
    "savefig.facecolor": SURFACE,
    "axes.edgecolor": BASELINE,
    "axes.labelcolor": INK_2,
    "xtick.color": MUTED,
    "ytick.color": MUTED,
    "text.color": INK,
    "axes.titlesize": 12,
    "font.size": 10,
})


def style_axes(ax, grid_axis="y"):
    """统一的收敛样式：细网格、去掉上/右边框、刻度朝外"""
    ax.set_axisbelow(True)
    ax.grid(True, axis=grid_axis, color=GRID, linewidth=0.8)
    ax.grid(False, axis="x" if grid_axis == "y" else "y")
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(BASELINE)
        ax.spines[side].set_linewidth(0.8)
    ax.tick_params(length=0)


def fmt_value(v):
    """把 HPWL 这类大数压成紧凑写法"""
    if v >= 1e9:
        return "%.2fe9" % (v / 1e9)
    if v >= 1e6:
        return "%.2fM" % (v / 1e6)
    if v >= 1e3:
        return "%.1fk" % (v / 1e3)
    return "%.0f" % v


def load_summary():
    rows = []
    with open(os.path.join(RESULTS, "summary.csv")) as f:
        for r in csv.DictReader(f):
            r["hpwl"] = float(r["hpwl"])
            r["hpwl_initial"] = float(r["hpwl_initial"])
            r["time_s"] = float(r["time_s"])
            r["memory_mb"] = float(r["memory_mb"])
            r["improve_vs_random_pct"] = float(r["improve_vs_random_pct"])
            rows.append(r)
    return rows


def get(rows, ds, algo):
    for r in rows:
        if r["dataset"] == ds and r["algorithm"] == algo:
            return r
    return None


# ---------------------------------------------------------------------------
# 图 1：HPWL 绝对值 —— 小倍数
# 三个数据集的 HPWL 跨了 9 个数量级（37 到 1e10），画在一个轴上后面几组会被压成一条线。
# 拆成三格、每格自带对数纵轴，才能同时看清三组。
# ---------------------------------------------------------------------------
def fig_hpwl_absolute(rows):
    fig, axes = plt.subplots(1, 3, figsize=(13, 4.2))
    for ax, ds in zip(axes, DATASET_ORDER):
        vals = [get(rows, ds, a)["hpwl"] for a in ALGO_ORDER]
        x = np.arange(len(ALGO_ORDER))
        bars = ax.bar(x, vals, width=0.62,
                      color=[SERIES[a] for a in ALGO_ORDER], zorder=3)
        ax.set_yscale("log")
        ax.set_title("%s\n%s" % (ds, DATASET_SIZE[ds]), color=INK)
        ax.set_xticks(x)
        ax.set_xticklabels([ALGO_LABEL[a] for a in ALGO_ORDER])
        ax.set_ylim(min(vals) * 0.25, max(vals) * 3.2)
        style_axes(ax)
        # 直接标数值：既是 relief 规则的补偿，也让对数轴不必靠目测读数
        for b, v in zip(bars, vals):
            ax.text(b.get_x() + b.get_width() / 2, v * 1.15, fmt_value(v),
                    ha="center", va="bottom", fontsize=9, color=INK_2)
    axes[0].set_ylabel("HPWL（对数刻度）")
    fig.suptitle("三种初始布局算法的 HPWL 绝对值对比", color=INK, fontsize=13)
    fig.tight_layout(rect=[0, 0, 1, 0.94])
    p = os.path.join(FIGDIR, "hpwl_absolute.png")
    fig.savefig(p, dpi=150)
    plt.close(fig)
    return p


# ---------------------------------------------------------------------------
# 图 2：改善率 —— 分组柱状图
#
# 随机布局是**基准**（改善率恒为 0），所以不画成柱子：
# 零高度的条既看不见，又让图例里挂着一个永远没有对应图形的系列。
# 基准改由标题和纵轴标签说明。
# ---------------------------------------------------------------------------
def fig_improvement(rows):
    fig, ax = plt.subplots(figsize=(9, 4.4))
    algos = [a for a in ALGO_ORDER if a != "random"]
    w = 0.30
    x = np.arange(len(DATASET_ORDER))
    for i, algo in enumerate(algos):
        vals = [get(rows, ds, algo)["improve_vs_random_pct"] for ds in DATASET_ORDER]
        pos = x + (i - (len(algos) - 1) / 2.0) * (w + 0.02)   # 柱间留缝
        bars = ax.bar(pos, vals, width=w, color=SERIES[algo],
                      label=ALGO_LABEL[algo], zorder=3)
        for b, v in zip(bars, vals):
            ax.text(b.get_x() + b.get_width() / 2, v + 1.6, "%.1f%%" % v,
                    ha="center", va="bottom", fontsize=9, color=INK_2)
    ax.set_xticks(x)
    ax.set_xticklabels(DATASET_ORDER)
    ax.set_ylabel("相对随机布局的 HPWL 改善率 (%)")
    ax.set_title("二次方程与聚类驱动器相对随机布局的改善率", color=INK, fontsize=13)
    ax.set_ylim(0, 112)
    style_axes(ax)
    ax.legend(frameon=False, ncol=2, loc="lower center", bbox_to_anchor=(0.5, -0.26))
    fig.tight_layout()
    p = os.path.join(FIGDIR, "improvement.png")
    fig.savefig(p, dpi=150, bbox_inches="tight")
    plt.close(fig)
    return p


# ---------------------------------------------------------------------------
# 图 3：二次方程法的收敛曲线 —— 小倍数
#
# 拆三格的理由与图1 相同（三个数据集量纲差得远）。
# 但格内用**线性**纵轴：每格自身的量程都不到 2 倍，
# 对数轴在这么窄的范围里会给出 6×10⁷ / 5×10⁷ 这种读不出差别的刻度。
#
# thin1 只有两个点、而且是上升的（30 → 37），这不是画错：
# 重加权在只有 2 个网络的最小数据集上没有统计意义。
# 算法对此有保护——最终结果取历史最优，所以 thin1 的 hpwl 是 30 而不是 37。
# ---------------------------------------------------------------------------
def fig_convergence():
    with open(os.path.join(RESULTS, "quadratic_convergence.csv")) as f:
        rows = [r for r in csv.DictReader(f)]
    fig, axes = plt.subplots(1, 3, figsize=(13, 3.9))
    for ax, ds in zip(axes, DATASET_ORDER):
        pts = [(int(r["iteration"]), int(r["hpwl"])) for r in rows if r["dataset"] == ds]
        if not pts:
            continue
        it, hp = zip(*sorted(pts))
        ax.plot(it, hp, color=SERIES["quadratic"], linewidth=2,
                marker="o", markersize=5, markerfacecolor=SURFACE,
                markeredgecolor=SERIES["quadratic"], markeredgewidth=1.6, zorder=3)
        lo, hi = min(hp), max(hp)
        pad = max((hi - lo) * 0.22, hi * 0.01)
        ax.set_ylim(lo - pad, hi + pad * 1.6)
        ax.set_xlim(min(it) - 0.3, max(it) + 0.3)
        ax.set_xticks(sorted(set(it)))
        ax.set_title("%s（%d 轮）" % (ds, len(it) - 1), color=INK)
        ax.set_xlabel("外层重加权迭代轮次")
        ax.yaxis.set_major_formatter(
            matplotlib.ticker.FuncFormatter(lambda v, _p: fmt_value(v)))
        style_axes(ax)
        # 只标首末两点，不给每个点都写数字
        ax.annotate(fmt_value(hp[0]), (it[0], hp[0]), textcoords="offset points",
                    xytext=(6, 7), fontsize=9, color=INK_2)
        ax.annotate(fmt_value(hp[-1]), (it[-1], hp[-1]), textcoords="offset points",
                    xytext=(-6, 7), fontsize=9, color=INK_2, ha="right")
    axes[0].set_ylabel("总 HPWL")
    fig.suptitle("二次方程解析布局的外层收敛曲线", color=INK, fontsize=13)
    fig.tight_layout(rect=[0, 0, 1, 0.92])
    p = os.path.join(FIGDIR, "quadratic_convergence.png")
    fig.savefig(p, dpi=150)
    plt.close(fig)
    return p


# ---------------------------------------------------------------------------
# 图 4：聚类粗化历史
#
# 这一张的「系列」是数据集而不是算法，而颜色在本报告里固定表示算法
# （橙色 = 聚类驱动，见其余 4 张图）。所以三条线同色是有意的，
# 数据集靠**线端直接标注**区分，不用图例——
# 同色的三条线配一个图例，图例等于没有信息。
# 三条线的形状本来就一致（每层约减半），比较的是层数和终点。
# ---------------------------------------------------------------------------
def fig_coarsening():
    with open(os.path.join(RESULTS, "cluster_coarsening.csv")) as f:
        rows = [r for r in csv.DictReader(f)]
    fig, ax = plt.subplots(figsize=(9.5, 4.6))
    for ds in DATASET_ORDER:
        pts = [(int(r["level"]), int(r["clusters"])) for r in rows if r["dataset"] == ds]
        if not pts:
            continue
        lv, cl = zip(*sorted(pts))
        ax.plot(lv, cl, color=SERIES["cluster"], linewidth=2,
                marker="o", markersize=5, markerfacecolor=SURFACE,
                markeredgecolor=SERIES["cluster"], markeredgewidth=1.6, zorder=3)
        # 起点处标数据集名（那里三条线分得最开），终点处标最终簇数
        ax.annotate(ds, (lv[0], cl[0]), textcoords="offset points",
                    xytext=(-8, 7), fontsize=9.5, color=INK_2, ha="right")
        ax.annotate("%d" % cl[-1], (lv[-1], cl[-1]), textcoords="offset points",
                    xytext=(7, -3), fontsize=9, color=INK_2)
    for y, label in ((200, "验收上界 200"), (50, "验收下界 50")):
        ax.axhline(y, color=MUTED, linewidth=1.0, linestyle=(0, (4, 3)), zorder=2)
        ax.text(0.1, y * 1.08, label, fontsize=8.5, color=MUTED, va="bottom")
    ax.set_yscale("log")
    ax.set_xlim(-1.6, 14.2)          # 左边留白给数据集名
    ax.set_xlabel("粗化层数")
    ax.set_ylabel("簇数（对数刻度）")
    ax.set_title("聚类驱动的多级粗化历史（橙色 = 聚类驱动算法）", color=INK, fontsize=13)
    style_axes(ax)
    fig.tight_layout()
    p = os.path.join(FIGDIR, "cluster_coarsening.png")
    fig.savefig(p, dpi=150)
    plt.close(fig)
    return p


# ---------------------------------------------------------------------------
# 图 5：耗时与内存 —— 两块独立面板
# 耗时和内存量纲不同，**不画双纵轴**（那是最常见的图表错误），拆成左右两块。
# ---------------------------------------------------------------------------
def fig_time_memory(rows):
    fig, axes = plt.subplots(1, 2, figsize=(12.5, 4.4))
    w = 0.24
    n = len(ALGO_ORDER)
    x = np.arange(len(DATASET_ORDER))

    specs = [("time_s", "耗时 (秒)", True, lambda v: "%.2f" % v if v >= 0.01 else "%.1e" % v),
             ("memory_mb", "峰值内存 (MB)", False, lambda v: "%.0f" % v)]
    handles, labels = None, None
    for ax, (key, ylabel, use_log, fmtf) in zip(axes, specs):
        vmin, vmax = None, None
        for i, algo in enumerate(ALGO_ORDER):
            vals = [get(rows, ds, algo)[key] for ds in DATASET_ORDER]
            pos = x + (i - (n - 1) / 2.0) * (w + 0.015)
            bars = ax.bar(pos, vals, width=w, color=SERIES[algo],
                          label=ALGO_LABEL[algo], zorder=3)
            for b, v in zip(bars, vals):
                vmin = v if vmin is None else min(vmin, v)
                vmax = v if vmax is None else max(vmax, v)
        # 纵轴范围必须包住全部数据：thin1 的耗时只有 1e-5 秒，
        # 写死下界会把它的柱子裁掉、标签甩到坐标区外面去
        if use_log:
            ax.set_yscale("log")
            ax.set_ylim(vmin * 0.25, vmax * 8)
        else:
            ax.set_ylim(0, vmax * 1.22)
        for i, algo in enumerate(ALGO_ORDER):
            vals = [get(rows, ds, algo)[key] for ds in DATASET_ORDER]
            for j, v in enumerate(vals):
                px = x[j] + (i - (n - 1) / 2.0) * (w + 0.015)
                ax.text(px, v * (1.35 if use_log else 1.02), fmtf(v),
                        ha="center", va="bottom", fontsize=7.5, color=INK_2)
        if handles is None:
            handles, labels = ax.get_legend_handles_labels()
        ax.set_xticks(x)
        ax.set_xticklabels(DATASET_ORDER)
        ax.set_ylabel(ylabel)
        style_axes(ax)
    axes[0].set_title("耗时", color=INK)
    axes[1].set_title("峰值内存", color=INK)
    # 图例统一放在整张图下方：放轴内会压住 adaptec1 那组柱子
    fig.legend(handles, labels, frameon=False, ncol=3,
               loc="lower center", bbox_to_anchor=(0.5, 0.005))
    fig.suptitle("三种算法的资源开销对比", color=INK, fontsize=13)
    fig.tight_layout(rect=[0, 0.07, 1, 0.93])
    p = os.path.join(FIGDIR, "time_memory.png")
    fig.savefig(p, dpi=150)
    plt.close(fig)
    return p


def main():
    os.makedirs(FIGDIR, exist_ok=True)
    rows = load_summary()
    for fn in (lambda: fig_hpwl_absolute(rows),
               lambda: fig_improvement(rows),
               fig_convergence,
               fig_coarsening,
               lambda: fig_time_memory(rows)):
        print("写出 %s" % fn())


if __name__ == "__main__":
    main()
