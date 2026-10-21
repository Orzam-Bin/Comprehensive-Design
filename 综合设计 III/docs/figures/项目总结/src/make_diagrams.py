#!/usr/bin/env python3
"""生成《项目总结报告》所需的示意图（PNG，300 DPI）。

设计原则：
- 只用 matplotlib，不引入 Graphviz / Mermaid / 浏览器；
- 中文字体用 Noto Sans CJK（本机已安装）；
- 每张图一个函数，输出到 ../png/；
- 需要改图时改这里重跑，图集可复现。

用法：
    python3 make_diagrams.py
"""

import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch, Rectangle

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.abspath(os.path.join(HERE, "..", "png"))
os.makedirs(OUT, exist_ok=True)

plt.rcParams["font.sans-serif"] = ["Noto Sans CJK JP", "Noto Sans CJK SC",
                                   "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False

INK = "#222222"
MUTED = "#555555"
GRID = "#d9d7cc"

BLUE = "#2a78d6"
ORANGE = "#eb6834"
GREEN = "#1baf7a"
PURPLE = "#7a5ea8"
GRAY = "#c3c2b7"
LIGHT_BLUE = "#dce8f7"
LIGHT_ORANGE = "#fbe3d8"
LIGHT_GREEN = "#d9f2e8"
LIGHT_PURPLE = "#e8e1f2"
LIGHT_GRAY = "#efeee8"


def canvas(title, figsize=(13, 8)):
    fig, ax = plt.subplots(figsize=figsize)
    fig.patch.set_facecolor("white")
    ax.set_xlim(0, 100)
    ax.set_ylim(0, 100)
    ax.axis("off")
    ax.text(50, 97.5, title, ha="center", va="center",
            fontsize=16, fontweight="bold", color=INK)
    return fig, ax


def box(ax, x, y, w, h, text, fc, ec=None, fs=10, bold=False,
        text_color=INK, lw=1.4, alpha=0.98):
    patch = FancyBboxPatch(
        (x, y), w, h,
        boxstyle="round,pad=0.45,rounding_size=1.1",
        linewidth=lw, edgecolor=ec or fc, facecolor=fc, alpha=alpha)
    ax.add_patch(patch)
    ax.text(x + w / 2.0, y + h / 2.0, text,
            ha="center", va="center", fontsize=fs, color=text_color,
            fontweight="bold" if bold else "normal", linespacing=1.35,
            wrap=True)


def arrow(ax, x1, y1, x2, y2, color=MUTED, lw=1.6, ls="-",
          style="-|>", rad=0.0, ms=13):
    a = FancyArrowPatch(
        (x1, y1), (x2, y2), arrowstyle=style,
        mutation_scale=ms, linewidth=lw, color=color,
        linestyle=ls, connectionstyle="arc3,rad=%s" % rad,
        shrinkA=2, shrinkB=2)
    ax.add_patch(a)


def label(ax, x, y, text, fs=8.5, color=MUTED, ha="center", va="center",
          bold=False):
    ax.text(x, y, text, ha=ha, va=va, fontsize=fs, color=color,
            fontweight="bold" if bold else "normal", linespacing=1.3)


def save(fig, name):
    path = os.path.join(OUT, name)
    fig.savefig(path, dpi=300, bbox_inches="tight", facecolor="white")
    plt.close(fig)
    print("wrote", path)


# ---------------------------------------------------------------------------
# 图 3-1 系统总体架构
# ---------------------------------------------------------------------------
def diagram_architecture():
    fig, ax = canvas("图 3-1  系统总体架构")

    # 层标签
    layers = [
        (81.0, 11.0, "输入层", LIGHT_GRAY),
        (64.0, 12.0, "解析层", LIGHT_ORANGE),
        (37.0, 20.0, "算法层", LIGHT_BLUE),
        (18.0, 13.0, "输出层", LIGHT_GREEN),
        (3.0, 9.0, "支撑层", LIGHT_GRAY),
    ]
    for y, h, name, color in layers:
        ax.add_patch(Rectangle((12, y), 84, h, facecolor=color,
                               edgecolor="none", alpha=0.55, zorder=0))
        ax.text(6.5, y + h / 2.0, name, ha="center", va="center",
                fontsize=10, color=MUTED, fontweight="bold")

    box(ax, 18, 82, 76, 9,
        "BookShelf 输入文件\n.aux / .scl / .nodes / .nets / .pl / .wts",
        "#ffffff", ec=GRAY, fs=10.5, bold=True)
    box(ax, 25, 65.5, 50, 10,
        "PlaceData 数据模型\nModule / Net / Pin / SiteRow / CRect",
        "#ffffff", ec=ORANGE, fs=10.5, bold=True)

    box(ax, 14, 39, 22, 15,
        "任务4  初始布局\n随机 / 聚类 / 二次方程\n输出 .pl + HPWL",
        LIGHT_BLUE, ec=BLUE, fs=9.5)
    box(ax, 39, 39, 22, 15,
        "任务5  ePlace\nBin/DCT/密度梯度/NAG\n输出 .pl + HPWL/τ/λ",
        LIGHT_ORANGE, ec=ORANGE, fs=9.5)
    box(ax, 64, 39, 22, 15,
        "任务7  Abacus\n行/自由段 + clump\n输出合法 .pl + 指标",
        LIGHT_GREEN, ec=GREEN, fs=9.5)

    box(ax, 16, 20, 32, 9,
        "任务6  可视化与导出\nCImg → BMP/PNG；GDSII",
        LIGHT_PURPLE, ec=PURPLE, fs=9.5)
    box(ax, 52, 20, 32, 9,
        "结果与证据\n.pl / CSV / 图集 / 日志",
        LIGHT_GRAY, ec=GRAY, fs=9.5)

    box(ax, 14, 4.5, 18, 6,
        "Common 公共类型", "#ffffff", ec=GRAY, fs=8.5)
    box(ax, 34, 4.5, 18, 6,
        "tests 单元 + 回归", "#ffffff", ec=GRAY, fs=8.5)
    box(ax, 54, 4.5, 18, 6,
        "experiments 脚本", "#ffffff", ec=GRAY, fs=8.5)
    box(ax, 74, 4.5, 18, 6,
        "独立复核 verify_*.py", "#ffffff", ec=GRAY, fs=8.5)

    arrow(ax, 55, 81.8, 55, 76.0)
    arrow(ax, 50, 65.2, 25, 55.0)
    arrow(ax, 50, 65.2, 50, 55.0)
    arrow(ax, 50, 65.2, 75, 55.0)
    arrow(ax, 36.4, 46.5, 39.0, 46.5)
    arrow(ax, 61.4, 46.5, 64.0, 46.5)
    arrow(ax, 72, 38.8, 60, 29.5)
    arrow(ax, 80, 38.8, 74, 29.5)
    arrow(ax, 70, 19.8, 70, 11.2, ls="--", lw=1.2)
    arrow(ax, 40, 19.8, 40, 11.2, ls="--", lw=1.2)


    save(fig, "图3-1_系统总体架构.png")


# ---------------------------------------------------------------------------
# 图 3-2 数据流与验证
# ---------------------------------------------------------------------------
def diagram_dataflow():
    fig, ax = canvas("图 3-2  数据流与独立验证")

    xs = [1.5, 17.5, 33.5, 49.5, 65.5, 81.5]
    texts = [
        "BookShelf\n输入文件",
        "解析\nPlaceData",
        "任务4\n初始布局",
        "任务5\nePlace",
        "任务7\nAbacus",
        "任务6\n可视化/GDS",
    ]
    colors = [LIGHT_GRAY, LIGHT_ORANGE, LIGHT_BLUE, LIGHT_ORANGE,
              LIGHT_GREEN, LIGHT_PURPLE]
    edges = [GRAY, ORANGE, BLUE, ORANGE, GREEN, PURPLE]

    for x, t, fc, ec in zip(xs, texts, colors, edges):
        box(ax, x, 62, 15, 13, t, fc, ec=ec, fs=9.5, bold=True)

    for i in range(len(xs) - 1):
        arrow(ax, xs[i] + 15.2, 68.5, xs[i + 1] - 0.3, 68.5)

    artifacts = [
        (17.5, "BookShelf\n原始文件"),
        (33.5, "PlaceData\n模块/网络/行"),
        (49.5, "*.pl\nHPWL"),
        (65.5, "*.pl\nHPWL / τ"),
        (81.5, "*_legal.pl\n0 重叠 / 100% 对齐"),
        (89.5, "*.bmp/png/gds\nCSV / 日志"),
    ]
    for x, t in artifacts:
        label(ax, x, 56.5, t, fs=8.2, color=MUTED)

    # 输入与输出的边界说明
    label(ax, 1.5, 79.5, "输入", fs=9, color=MUTED, ha="left", bold=True)
    label(ax, 81.5, 79.5, "输出", fs=9, color=MUTED, ha="left", bold=True)

    # 验证层
    box(ax, 8, 26, 19, 10,
        "单元测试\nctest 4/4", "#ffffff", ec=BLUE, fs=8.8)
    box(ax, 30, 26, 19, 10,
        "课堂测试1\nverify.sh 逐字符", "#ffffff", ec=ORANGE, fs=8.8)
    box(ax, 52, 26, 19, 10,
        "异源复核\nverify_task5/6/7.py", "#ffffff", ec=GREEN, fs=8.8)
    box(ax, 74, 26, 20, 10,
        "数据集检查\nrun_task7.sh --check", "#ffffff", ec=PURPLE, fs=8.8)

    for x in [17.5, 39.5, 61.5, 84.0]:
        arrow(ax, x, 36.5, x, 61.5, ls="--", lw=1.1, color=GRAY, ms=10)

    label(ax, 50, 17, "验证与确认贯穿整个流程：单元 → 集成 → 数据集 → 验收", fs=9,
          color=MUTED)
    label(ax, 50, 84, "同一份数据模型驱动任务4/5/6/7；每个阶段都保留可复核的产物",
          fs=9, color=MUTED)

    save(fig, "图3-2_数据流与独立验证.png")


# ---------------------------------------------------------------------------
# 图 3-3 任务4-7 算法链路
# ---------------------------------------------------------------------------
def diagram_pipeline():
    fig, ax = canvas("图 3-3  任务4–7 算法链路")

    rows = [
        (72, "任务4  初始布局",
         "随机撒点 / 多级聚类 / 二次方程解析求解",
         "输出 .pl；HPWL 从随机提升 95%+", LIGHT_BLUE, BLUE),
        (50, "任务5  ePlace 全局布局",
         "Filler/Bin → DCT 密度场 → 解析梯度 → LSE 线长 → NAG",
         "输出 .pl；记录 HPWL / τ / λ 轨迹", LIGHT_ORANGE, ORANGE),
        (28, "任务7  Abacus 合法化",
         "行/自由段 → 候选段 → clump 二次优化 → 避障",
         "输出合法 .pl；重叠 0、行/site 100%", LIGHT_GREEN, GREEN),
        (8, "任务6  可视化与导出",
         "坐标变换 → 分层渲染 → BMP/PNG；GDSII BOUNDARY",
         "输出图集 / 元数据 / GDSII", LIGHT_PURPLE, PURPLE),
    ]

    for y, title, desc, result, fc, ec in rows:
        box(ax, 5, y, 24, 13, title, fc, ec=ec, fs=9.5, bold=True)
        box(ax, 32, y, 42, 13, desc, "#ffffff", ec=ec, fs=8.6)
        box(ax, 77, y, 19, 13, result, LIGHT_GRAY, ec=GRAY, fs=8.2)

    for y1, y2 in [(72, 63), (50, 41), (28, 21)]:
        arrow(ax, 50, y1 - 0.3, 50, y2 + 0.3, lw=1.8)


    label(ax, 50, 2.5, "每一阶段都可以独立运行、保存 .pl、被 Python 复核",
          fs=9, color=MUTED)

    save(fig, "图3-3_任务4-7算法链路.png")


# ---------------------------------------------------------------------------
# 图 5-1 测试 V 模型
# ---------------------------------------------------------------------------
def diagram_vmodel():
    fig, ax = canvas("图 5-1  测试 V 模型与质量门禁", figsize=(13, 8))

    left = [
        (12, 76, "需求分析", "FR / NFR / 验收标准", LIGHT_BLUE, BLUE),
        (12, 55, "概要设计", "架构 / 模块 / 接口", LIGHT_ORANGE, ORANGE),
        (12, 34, "详细设计", "数据结构 / 算法 / 复杂度", LIGHT_GREEN, GREEN),
    ]
    right = [
        (70, 76, "验收测试", "课堂测试1 / 三数据集 --check", LIGHT_GREEN, GREEN),
        (70, 55, "集成测试", "CLI 端到端 / 独立复核", LIGHT_ORANGE, ORANGE),
        (70, 34, "单元测试", "ctest 4/4 / 355 条断言", LIGHT_BLUE, BLUE),
    ]

    for x, y, title, desc, fc, ec in left + right:
        box(ax, x, y, 20, 12, title + "\n" + desc, fc, ec=ec, fs=8.8,
            bold=False)

    box(ax, 34, 10, 32, 10,
        "编码与实现\nsrc/ + tests/ + experiments/", LIGHT_GRAY, ec=GRAY,
        fs=9.5, bold=True)

    # V 形主路径
    arrow(ax, 22, 75.8, 22, 67.4)
    arrow(ax, 22, 54.8, 22, 46.4)
    arrow(ax, 22, 33.8, 34, 20.5)
    arrow(ax, 66, 20.5, 80, 33.8)
    arrow(ax, 80, 46.4, 80, 54.8)
    arrow(ax, 80, 67.4, 80, 75.8)

    # 对应层级的虚线
    for y, text in [(82, "需求 ↔ 验收"), (61, "设计 ↔ 集成"), (40, "详细设计 ↔ 单元")]:
        arrow(ax, 32.5, y, 69.5, y, ls="--", lw=1.2,
              color=GRAY, style="<|-|>", ms=10)
        label(ax, 51, y + 2.2, text, fs=8.5, color=MUTED)

    label(ax, 8, 90, "验证（Verification）", fs=9, color=MUTED, bold=True)
    label(ax, 92, 90, "确认（Validation）", fs=9, color=MUTED, bold=True)

    save(fig, "图5-1_测试V模型.png")


# ---------------------------------------------------------------------------
# 图 7-1 Git 工作流与质量门禁
# ---------------------------------------------------------------------------
def diagram_gitflow():
    fig, ax = canvas("图 7-1  Git 工作流与质量门禁", figsize=(13, 8))

    # main 线
    ax.plot([8, 94], [35, 35], color=INK, lw=2.4, zorder=1)
    label(ax, 5, 35, "main", fs=10, color=INK, ha="right", bold=True)

    merges = [22, 40, 58, 76, 90]
    tasks = ["任务4", "任务5", "任务6", "任务7", "文档/重构"]
    for x, t in zip(merges, tasks):
        ax.scatter([x], [35], s=70, color=BLUE, zorder=3)
        label(ax, x, 31, t, fs=8.5, color=MUTED)

    # feature 分支
    for x, name in zip([22, 40, 58, 76, 90],
                       ["feature/task4-*", "feature/task5-*",
                        "feature/task6-*", "feature/task7-*", "docs/*"]):
        ax.plot([x - 6, x - 6, x], [35, 62, 62], color=ORANGE, lw=1.8)
        ax.plot([x, x], [62, 35], color=ORANGE, lw=1.8)
        label(ax, x - 6, 66, name, fs=8, color=ORANGE)

    # 质量门禁
    for x in merges:
        arrow(ax, x, 34.6, x, 24.5, ls="--", lw=1.1, color=GRAY, ms=9)
        box(ax, x - 6.5, 15, 13, 8.5,
            "build\nctest\nverify.sh", "#ffffff", ec=GREEN, fs=7.5)
        arrow(ax, x, 14.6, x, 8.5, ls="--", lw=1.1, color=GRAY, ms=9)
        label(ax, x, 5, "PASS", fs=7.8, color=GREEN, bold=True)

    label(ax, 50, 88, "每个任务在 feature 分支开发；合并前固定跑构建、ctest、课堂测试1",
          fs=9.5, color=MUTED)
    label(ax, 50, 79, "commit 前缀：feat / test / docs / experiment / fix / merge",
          fs=9, color=MUTED)

    save(fig, "图7-1_Git工作流.png")


if __name__ == "__main__":
    diagram_architecture()
    diagram_dataflow()
    diagram_pipeline()
    diagram_vmodel()
    diagram_gitflow()
