#!/usr/bin/env python3
"""任务7 的图集：合法化前后对比图与汇总柱状图。

用法：
    python3 plot_task7.py compare <before.png> <after.png> <out.png> <dataset>
    python3 plot_task7.py summary

compare 用 Pillow 把两张布局图并排（C++ 只画 BMP，PNG 由本脚本/转换脚本处理）。
summary 读 code/experiments/results/task7_summary.csv，画 HPWL / 位移 / 重叠三张图。
"""

import csv
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RESULTS = os.path.join(ROOT, "results")
FIGDIR = os.path.join(ROOT, "figures", "task7")

DATASETS = ["thin1", "adaptec1", "adaptec4"]
COLORS = {
    "thin1": "#2a78d6",
    "adaptec1": "#eb6834",
    "adaptec4": "#1baf7a",
}


def compare(before_path, after_path, out_path, dataset):
    from PIL import Image, ImageDraw

    a = Image.open(before_path).convert("RGB")
    b = Image.open(after_path).convert("RGB")
    h = max(a.height, b.height)
    margin = 24
    label_h = 48
    w = a.width + b.width + margin * 3
    canvas = Image.new("RGB", (w, h + label_h + margin * 2), (255, 255, 255))

    canvas.paste(a, (margin, label_h + margin))
    canvas.paste(b, (margin * 2 + a.width, label_h + margin))

    draw = ImageDraw.Draw(canvas)
    draw.text((margin, 8), "%s  before (ePlace)" % dataset, fill=(40, 40, 40))
    draw.text((margin * 2 + a.width, 8), "after (Abacus legalized)",
              fill=(40, 40, 40))

    parent = os.path.dirname(out_path)
    if parent:
        os.makedirs(parent, exist_ok=True)
    canvas.save(out_path, "PNG", optimize=True)
    print("[plot7] %s" % out_path)


def read_csv():
    path = os.path.join(RESULTS, "task7_summary.csv")
    rows = {}
    with open(path) as f:
        for r in csv.DictReader(f):
            rows[r["dataset"]] = r
    return rows


def style(ax):
    for spine in ("top", "right"):
        ax.spines[spine].set_visible(False)
    ax.spines["left"].set_color("#8a8a80")
    ax.spines["bottom"].set_color("#8a8a80")
    ax.tick_params(colors="#4a4a44", labelsize=9)
    ax.yaxis.grid(True, color="#e6e4da", linewidth=0.8)
    ax.set_axisbelow(True)


def summary():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    rows = read_csv()
    names = [d for d in DATASETS if d in rows]
    if not names:
        print("没有 CSV 数据")
        return

    os.makedirs(FIGDIR, exist_ok=True)

    # 1) HPWL before / after（log）
    fig, ax = plt.subplots(figsize=(7.2, 4.0))
    xs = range(len(names))
    width = 0.36
    before = [float(rows[n]["hpwl_before"]) for n in names]
    after = [float(rows[n]["hpwl_after"]) for n in names]
    ax.bar([i - width / 2 for i in xs], before, width,
           color="#c3c2b7", label="before (ePlace)")
    ax.bar([i + width / 2 for i in xs], after, width,
           color="#2a78d6", label="after (legalized)")
    ax.set_yscale("log")
    ax.set_xticks(list(xs))
    ax.set_xticklabels(names)
    ax.set_ylabel("HPWL (log scale)")
    ax.set_title("Task 7: HPWL before / after legalization")
    ax.legend(frameon=False)
    for i, (a, b) in enumerate(zip(before, after)):
        ax.text(i - width / 2, a, "%.2g" % a, ha="center", va="bottom", fontsize=8)
        ax.text(i + width / 2, b, "%.2g" % b, ha="center", va="bottom", fontsize=8)
    style(ax)
    fig.tight_layout()
    out = os.path.join(FIGDIR, "task7_hpwl.png")
    fig.savefig(out, dpi=160)
    plt.close(fig)
    print("[plot7] %s" % out)

    # 2) 位移：每单元 L1 与最大位移（log）
    fig, axes = plt.subplots(1, 2, figsize=(8.4, 3.8))
    l1_per = [float(rows[n]["displacement_l1"]) / max(1.0, float(rows[n]["cells"]))
              for n in names]
    dmax = [float(rows[n]["displacement_max"]) for n in names]
    axes[0].bar(xs, l1_per, color=[COLORS.get(n, "#2a78d6") for n in names])
    axes[0].set_xticks(list(xs))
    axes[0].set_xticklabels(names)
    axes[0].set_ylabel("mean L1 displacement per cell")
    axes[0].set_title("Displacement per cell")
    for i, v in enumerate(l1_per):
        axes[0].text(i, v, "%.1f" % v, ha="center", va="bottom", fontsize=8)
    axes[1].bar(xs, dmax, color=[COLORS.get(n, "#2a78d6") for n in names])
    axes[1].set_xticks(list(xs))
    axes[1].set_xticklabels(names)
    axes[1].set_ylabel("max L1 displacement (log)")
    axes[1].set_title("Worst-case displacement")
    axes[1].set_yscale("log")
    for i, v in enumerate(dmax):
        axes[1].text(i, v, "%.1f" % v, ha="center", va="bottom", fontsize=8)
    for ax in axes:
        style(ax)
    fig.suptitle("Task 7: legalization movement", fontsize=11)
    fig.tight_layout(rect=[0, 0, 1, 0.94])
    out = os.path.join(FIGDIR, "task7_displacement.png")
    fig.savefig(out, dpi=160)
    plt.close(fig)
    print("[plot7] %s" % out)

    # 3) 重叠面积 before / after（log；after=0 用 1 占位并标注 0）
    fig, ax = plt.subplots(figsize=(7.2, 4.0))
    ov_b = [max(1.0, float(rows[n]["overlap_area_before"])) for n in names]
    ov_a = [max(1.0, float(rows[n]["overlap_area_after"])) for n in names]
    ax.bar([i - width / 2 for i in xs], ov_b, width,
           color="#c3c2b7", label="before")
    ax.bar([i + width / 2 for i in xs], ov_a, width,
           color="#1baf7a", label="after")
    ax.set_yscale("log")
    ax.set_xticks(list(xs))
    ax.set_xticklabels(names)
    ax.set_ylabel("overlap area (log scale)")
    ax.set_title("Task 7: movable-movable overlap area")
    ax.legend(frameon=False)
    for i, (a, b) in enumerate(zip(ov_b, ov_a)):
        ax.text(i - width / 2, a, "%.2g" % float(rows[names[i]]["overlap_area_before"]),
                ha="center", va="bottom", fontsize=8)
        ax.text(i + width / 2, b, "%.2g" % float(rows[names[i]]["overlap_area_after"]),
                ha="center", va="bottom", fontsize=8)
    style(ax)
    fig.tight_layout()
    out = os.path.join(FIGDIR, "task7_overlap.png")
    fig.savefig(out, dpi=160)
    plt.close(fig)
    print("[plot7] %s" % out)


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == "compare":
        if len(sys.argv) != 6:
            print(__doc__)
            return 2
        compare(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
        return 0
    if len(sys.argv) >= 2 and sys.argv[1] == "summary":
        summary()
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main())
