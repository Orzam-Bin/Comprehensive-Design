#!/usr/bin/env python3
"""独立复核任务5 的几何量。

这个脚本刻意不使用 C++ 侧的任何中间结果，只读 BookShelf 原始文件和
一个布局结果 .pl，复核：

  1. .pl 的 HPWL（按 center + pin offset 的约定）；
  2. .pl 里没有混入 filler（行数 == 设计里的单元/终端总数）；
  3. 终端在 core 内的总面积；
  4. SiteRow 覆盖不到的 dark 面积。

用法：
    python3 verify_task5.py <数据集目录> <主文件名> [pl 文件] [期望 HPWL]

例：
    python3 verify_task5.py ../../data/BookShelf/adaptec1 adaptec1 \
        results/placements/adaptec1_eplace.pl 58905857
"""

import os
import re
import sys

import bookshelf


def parse_scl(path):
    """返回 [(coordinate, height, subrow_origin, num_sites), ...]。"""
    text = open(path).read()
    pattern = (r"CoreRow\s+\w+\s+Coordinate\s*:\s*([\d.]+)\s+"
               r"Height\s*:\s*([\d.]+).*?"
               r"SubrowOrigin\s*:\s*([\d.]+)\s+NumSites\s*:\s*(\d+)")
    return [(float(c), float(h), float(o), int(n))
            for c, h, o, n in re.findall(pattern, text, re.S)]


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2

    data_dir = sys.argv[1]
    base = sys.argv[2]
    pl_path = sys.argv[3] if len(sys.argv) > 3 else os.path.join(data_dir, base + ".pl")
    expected_hpwl = float(sys.argv[4]) if len(sys.argv) > 4 else None

    design = bookshelf.load(data_dir, base)
    design.read_pl(pl_path)

    hpwl = bookshelf.total_hpwl(design)
    print("HPWL(%s): %.6f" % (os.path.basename(pl_path), hpwl))
    if expected_hpwl is not None:
        # C++ 侧用 (long long) 打印 HPWL（与任务4 的整数输出风格一致），
        # 因此允许 1 个单位的截断误差；大数值再叠加 1e-5 的相对容差。
        diff = abs(hpwl - expected_hpwl)
        tol = max(1.0, 1e-5 * abs(expected_hpwl))
        print("C++ 自报: %.6f   绝对误差: %.6f   容差: %.6f"
              % (expected_hpwl, diff, tol))
        if diff > tol:
            print("FAIL: HPWL 与 C++ 自报不一致")
            return 1

    # filler 只存在于任务5 内部，不能出现在 .pl 里
    pl_lines = [line for line in open(pl_path)
                if line.strip()
                and not line.lstrip().startswith("#")
                and not line.startswith("UCLA")]
    print("pl entries: %d   design cells: %d" % (len(pl_lines), len(design.cells)))
    if len(pl_lines) != len(design.cells):
        print("FAIL: .pl 行数与设计单元数不一致（filler 泄漏？）")
        return 1

    rows = parse_scl(os.path.join(data_dir, base + ".scl"))
    if not rows:
        print("FAIL: 无法解析 .scl")
        return 1

    llx = min(r[2] for r in rows)
    lly = min(r[0] for r in rows)
    urx = max(r[2] + r[3] for r in rows)
    ury = max(r[0] + r[1] for r in rows)
    core_area = (urx - llx) * (ury - lly)
    row_area = sum(r[1] * r[3] for r in rows)
    dark_area = core_area - row_area

    terminal_area = 0.0
    for cell in design.terminals:
        x0 = max(cell.x, llx)
        x1 = min(cell.x + cell.width, urx)
        y0 = max(cell.y, lly)
        y1 = min(cell.y + cell.height, ury)
        if x1 > x0 and y1 > y0:
            terminal_area += (x1 - x0) * (y1 - y0)

    print("core: (%.0f,%.0f)-(%.0f,%.0f)  area=%.0f"
          % (llx, lly, urx, ury, core_area))
    print("terminal_area_in_core=%.0f  row_area=%.0f  dark_area=%.0f"
          % (terminal_area, row_area, dark_area))

    # 与任务5 开发步骤 §3.1 的基线对照
    expected = {
        "adaptec1": (49164072.0, 0.0),
        "adaptec4": (263025576.0, 882432.0),
        "thin1": (0.0, 0.0),
    }
    if base in expected:
        et, ed = expected[base]
        if abs(terminal_area - et) > 1.0:
            print("FAIL: 终端面积 %.0f != 期望 %.0f" % (terminal_area, et))
            return 1
        if abs(dark_area - ed) > 1.0:
            print("FAIL: dark 面积 %.0f != 期望 %.0f" % (dark_area, ed))
            return 1

    print("PASS: 几何量一致")
    return 0


if __name__ == "__main__":
    sys.exit(main())
