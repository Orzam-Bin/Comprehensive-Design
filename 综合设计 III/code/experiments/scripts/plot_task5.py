#!/usr/bin/env python3
"""把任务5 的 --trace 日志画成收敛图与汇总图。

输入：code/experiments/logs/<dataset>_eplace.log 与 code/experiments/results/task5_summary.csv
输出：code/experiments/figures/task5_*.png

用法：
    python3 plot_task5.py
"""

import csv
import os
import re

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGDIR = os.path.join(ROOT, "logs")
RESULTS = os.path.join(ROOT, "results")
FIGDIR = os.path.join(ROOT, "figures")
os.makedirs(FIGDIR, exist_ok=True)

COLORS = {
    "thin1": "#2a78d6",
    "adaptec1": "#eb6834",
    "adaptec4": "#1baf7a",
}
DATASETS = ["thin1", "adaptec1", "adaptec4"]

SURFACE = "#fcfcfb"
INK = "#0b0b0b"
INK_2 = "#52514e"
MUTED = "#898781"
GRID = "#e1e0d9"
BASELINE = "#c3c2b7"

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


def style_axes(ax):
    ax.set_axisbelow(True)
    ax.grid(axis="y", color=GRID, linewidth=0.7)
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)


def parse_log(path):
    """解析 iter 行，返回 dict of lists。"""
    rows = []
    pattern = re.compile(
        r"^iter\s+(\d+)\s+hpwl\s+(\d+)\s+tau\s+([\d.eE+-]+)"
        r"(?:\s+tau_cells\s+([\d.eE+-]+))?"
        r"(?:\s+lambda\s+([\d.eE+-]+))?"
        r"(?:\s+gmax\s+([\d.eE+-]+))?"
        r"(?:\s+clip\s+([\d.eE+-]+))?"
        r"(?:\s+D\s+([\d.eE+-]+))?"
    )
    with open(path, errors="ignore") as f:
        for line in f:
            m = pattern.match(line.strip())
            if not m:
                continue
            rows.append({
                "iter": int(m.group(1)),
                "hpwl": float(m.group(2)),
                "tau": float(m.group(3)),
                "tau_cells": float(m.group(4)) if m.group(4) else None,
                "lambda": float(m.group(5)) if m.group(5) else None,
                "gmax": float(m.group(6)) if m.group(6) else None,
                "clip": float(m.group(7)) if m.group(7) else None,
                "D": float(m.group(8)) if m.group(8) else None,
            })
    return rows


def parse_summary(path):
    if not os.path.exists(path):
        return []
    with open(path) as f:
        return list(csv.DictReader(f))


def plot_convergence():
    fig, axes = plt.subplots(1, 2, figsize=(11, 4.2))
    any_data = False

    for name in DATASETS:
        path = os.path.join(LOGDIR, name + "_eplace.log")
        if not os.path.exists(path):
            continue
        rows = parse_log(path)
        if not rows:
            continue
        any_data = True
        its = [0] + [r["iter"] for r in rows]
        hpwl = [rows[0]["hpwl"]] + [r["hpwl"] for r in rows]
        base = hpwl[0] if hpwl[0] > 0 else 1.0
        ratio = [v / base for v in hpwl]
        tau = [None] + [r["tau"] for r in rows]
        # 第 0 轮 τ 从日志里拿不到，留空
        axes[0].plot(its[1:], ratio[1:], color=COLORS[name],
                     linewidth=1.8, label=name)
        axes[1].plot(its[1:], tau[1:], color=COLORS[name],
                     linewidth=1.8, label=name)

    if not any_data:
        print("没有找到任务5 的 trace 日志，跳过收敛图")
        plt.close(fig)
        return

    axes[0].axhline(1.0, color=BASELINE, linewidth=0.9)
    axes[0].set_title("HPWL / 初始 HPWL")
    axes[0].set_xlabel("迭代")
    axes[0].set_ylabel("相对线长")
    axes[0].legend(frameon=False)

    axes[1].axhline(0.1, color=BASELINE, linewidth=0.9, linestyle="--")
    axes[1].set_title("密度溢出率 τ")
    axes[1].set_xlabel("迭代")
    axes[1].set_ylabel("τ")
    axes[1].legend(frameon=False)

    for ax in axes:
        style_axes(ax)
    fig.tight_layout()
    out = os.path.join(FIGDIR, "task5_hpwl_tau.png")
    fig.savefig(out, dpi=160)
    plt.close(fig)
    print("写入", out)


def plot_lambda():
    fig, axes = plt.subplots(1, 2, figsize=(11, 4.2))
    any_data = False

    for name in DATASETS:
        path = os.path.join(LOGDIR, name + "_eplace.log")
        if not os.path.exists(path):
            continue
        rows = parse_log(path)
        if not rows or rows[0]["lambda"] is None:
            continue
        any_data = True
        its = [r["iter"] for r in rows]
        lam = [r["lambda"] for r in rows]
        tc = [r["tau_cells"] for r in rows if r["tau_cells"] is not None]
        axes[0].plot(its, lam, color=COLORS[name], linewidth=1.8, label=name)
        if len(tc) == len(its):
            axes[1].plot(its, tc, color=COLORS[name], linewidth=1.8, label=name)

    if not any_data:
        print("没有 λ 数据，跳过 λ 图")
        plt.close(fig)
        return

    axes[0].set_yscale("log")
    axes[0].set_title("密度权重 λ（对数轴）")
    axes[0].set_xlabel("迭代")
    axes[0].set_ylabel("λ")
    axes[0].legend(frameon=False)

    axes[1].set_title("仅可移动单元的溢出率 τ_cells")
    axes[1].set_xlabel("迭代")
    axes[1].set_ylabel("τ_cells")
    axes[1].legend(frameon=False)

    for ax in axes:
        style_axes(ax)
    fig.tight_layout()
    out = os.path.join(FIGDIR, "task5_lambda.png")
    fig.savefig(out, dpi=160)
    plt.close(fig)
    print("写入", out)


def plot_summary_bars():
    rows = parse_summary(os.path.join(RESULTS, "task5_summary.csv"))
    if not rows:
        print("没有 task5_summary.csv，跳过汇总图")
        return

    by_name = {r["dataset"]: r for r in rows}
    names = [n for n in DATASETS if n in by_name]
    if not names:
        return

    fig, axes = plt.subplots(1, 2, figsize=(11, 4.2))
    width = 0.36
    result_color = "#2a78d6"

    # thin1 的 HPWL 只有几十，混进百万量级的柱状图会变成 0；
    # 它的密度数据本身也无效，HPWL 面板只画 adaptec1/adaptec4。
    names_hpwl = [n for n in names
                  if float(by_name[n]["hpwl_initial"]) >= 1e6]
    xh = range(len(names_hpwl))
    hpwl0 = [float(by_name[n]["hpwl_initial"]) / 1e6 for n in names_hpwl]
    hpwl1 = [float(by_name[n]["hpwl"]) / 1e6 for n in names_hpwl]

    axes[0].bar([i - width / 2 for i in xh], hpwl0, width,
                color="#c3c2b7", label="任务4 初值")
    axes[0].bar([i + width / 2 for i in xh], hpwl1, width,
                color=result_color, label="任务5 结果")
    axes[0].set_xticks(list(xh))
    axes[0].set_xticklabels(names_hpwl)
    axes[0].set_title("HPWL（百万，thin1 量级过小未画）")
    axes[0].legend(frameon=False)
    for i, (a, b) in enumerate(zip(hpwl0, hpwl1)):
        axes[0].text(i - width / 2, a, "%.1f" % a,
                     ha="center", va="bottom", fontsize=8, color=INK_2)
        axes[0].text(i + width / 2, b, "%.1f" % b,
                     ha="center", va="bottom", fontsize=8, color=INK_2)

    x = range(len(names))
    tau0 = [float(by_name[n]["tau_initial"]) for n in names]
    tau1 = [float(by_name[n]["tau"]) for n in names]

    axes[1].bar([i - width / 2 for i in x], tau0, width,
                color="#c3c2b7", label="初值 τ")
    axes[1].bar([i + width / 2 for i in x], tau1, width,
                color=result_color, label="结果 τ")
    axes[1].set_xticks(list(x))
    axes[1].set_xticklabels(names)
    axes[1].set_title("密度溢出率 τ")
    axes[1].legend(frameon=False)
    for i, (a, b) in enumerate(zip(tau0, tau1)):
        axes[1].text(i - width / 2, a, "%.3f" % a,
                     ha="center", va="bottom", fontsize=8, color=INK_2)
        axes[1].text(i + width / 2, b, "%.3f" % b,
                     ha="center", va="bottom", fontsize=8, color=INK_2)

    for ax in axes:
        style_axes(ax)
    fig.tight_layout()
    out = os.path.join(FIGDIR, "task5_summary_bars.png")
    fig.savefig(out, dpi=160)
    plt.close(fig)
    print("写入", out)


if __name__ == "__main__":
    plot_convergence()
    plot_lambda()
    plot_summary_bars()
