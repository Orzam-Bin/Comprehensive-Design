#!/usr/bin/env python3
"""在 KLayout 内加载 GDSII 并做结构核对。

这个脚本由 KLayout 自带的 Python 解释器执行（不是系统 python3）：

    klayout -b -rd gds=... -rd data_dir=... -rd base=... -rd pl=... \
        -r code/experiments/scripts/klayout_check.py

它独立于 C++ 和 verify_gdsii.py，用 KLayout 的数据库 API 检查：
  - 顶层单元名、DBU；
  - 层 1/2/3/10 的图形数量；
  - 顶层 bbox 与 .pl/.nodes 算出的范围一致。
"""

import os
import re
import sys

import pya


def read_scl_core(path):
    rows = []
    cur = {}
    with open(path) as f:
        for line in f:
            s = line.strip()
            if not s or s.startswith("#"):
                continue
            if s.startswith("CoreRow"):
                cur = {}
                continue
            if s == "End":
                if cur:
                    bottom = cur.get("Coordinate")
                    height = cur.get("Height")
                    start = cur.get("SubrowOrigin")
                    step = cur.get("Sitewidth")
                    nsites = cur.get("NumSites")
                    if None not in (bottom, height, start, step, nsites):
                        rows.append((start, bottom,
                                     start + nsites * step, bottom + height))
                cur = {}
                continue
            for k, v in re.findall(r"([A-Za-z]+)\s*:\s*([0-9.+-]+)", s):
                cur[k] = float(v)
    if not rows:
        return None
    return (min(r[0] for r in rows), min(r[1] for r in rows),
            max(r[2] for r in rows), max(r[3] for r in rows))


def load_cells(nodes_path, pl_path):
    cells = []
    with open(nodes_path) as f:
        for line in f:
            p = line.split()
            if not p or ":" in line or p[0].startswith("Num"):
                continue
            try:
                w, h = float(p[1]), float(p[2])
            except (ValueError, IndexError):
                continue
            is_term = len(p) >= 4 and p[3] == "terminal"
            cells.append([p[0], w, h, is_term, 0.0, 0.0])

    pos = {}
    with open(pl_path) as f:
        for line in f:
            p = line.split()
            if len(p) < 3:
                continue
            try:
                pos[p[0]] = (float(p[1]), float(p[2]))
            except ValueError:
                continue

    for c in cells:
        if c[0] in pos:
            c[4], c[5] = pos[c[0]]
    return cells


def main():
    cells = load_cells(os.path.join(data_dir, base + ".nodes"), pl)
    movable = [c for c in cells if not c[3]]
    terminals = [c for c in cells if c[3]]

    ly = pya.Layout()
    ly.read(gds)
    top = ly.top_cell()

    ok = True

    def check(cond, msg, detail=""):
        nonlocal ok
        if cond:
            print("  [PASS] " + msg)
        else:
            ok = False
            print("  [FAIL] " + msg + (("  " + detail) if detail else ""))

    print("== KLayout 核对: %s ==" % gds)
    print("  top_cell=%s dbu=%.6f cells=%d" %
          (top.name, ly.dbu, ly.cells()))

    check(top.name == "TOP", "顶层单元名为 TOP", top.name)
    check(abs(ly.dbu - 0.001) < 1e-12, "DBU = 0.001 um", str(ly.dbu))

    counts = {}
    layer_bbox = {}
    for li in ly.layer_indices():
        info = ly.get_info(li)
        if info.layer not in (1, 2, 3, 10):
            continue
        shapes = top.shapes(li)
        counts[info.layer] = shapes.size()

        # KLayout 自己遍历所有图形，求该层 bbox。
        # 这比只数数量更能证明“打开后看到的位置是对的”。
        b = None
        for s in shapes.each():
            bb = s.bbox()
            if b is None:
                b = [bb.left, bb.bottom, bb.right, bb.top]
            else:
                b[0] = min(b[0], bb.left)
                b[1] = min(b[1], bb.bottom)
                b[2] = max(b[2], bb.right)
                b[3] = max(b[3], bb.top)
        if b is not None:
            layer_bbox[info.layer] = tuple(b)

    check(counts.get(1, 0) + counts.get(2, 0) == len(movable),
          "layer 1/2 图形数 = 可移动单元数",
          "klayout=%d cells=%d" % (counts.get(1, 0) + counts.get(2, 0),
                                   len(movable)))
    check(counts.get(3, 0) == len(terminals),
          "layer 3 图形数 = 终端数",
          "klayout=%d terms=%d" % (counts.get(3, 0), len(terminals)))
    check(counts.get(10, 0) == 1, "layer 10 核心边框唯一")

    def cells_bbox(lst):
        if not lst:
            return None
        return (min(c[4] for c in lst),
                min(c[5] for c in lst),
                max(c[4] + c[1] for c in lst),
                max(c[5] + c[2] for c in lst))

    def close_bbox(got, want):
        return got is not None and want is not None and \
            all(abs(a - b) <= 1 for a, b in zip(got, want))

    # layer 1 + 2 合起来对应所有可移动单元
    move_bbox = None
    for lay in (1, 2):
        b = layer_bbox.get(lay)
        if b is None:
            continue
        if move_bbox is None:
            move_bbox = list(b)
        else:
            move_bbox[0] = min(move_bbox[0], b[0])
            move_bbox[1] = min(move_bbox[1], b[1])
            move_bbox[2] = max(move_bbox[2], b[2])
            move_bbox[3] = max(move_bbox[3], b[3])
    check(close_bbox(move_bbox, cells_bbox(movable)),
          "layer 1/2 bbox 与 .pl 可移动单元一致",
          "klayout=%s pl=%s" % (move_bbox, cells_bbox(movable)))
    check(close_bbox(layer_bbox.get(3), cells_bbox(terminals)),
          "layer 3 bbox 与 .pl 终端一致",
          "klayout=%s pl=%s" % (layer_bbox.get(3), cells_bbox(terminals)))

    # 期望范围：核心 + 所有单元/终端（与 C++ computePlotBounds 同口径，
    # 但这里只用 .pl/.nodes 计算，不读 C++ 中间结果）。
    xs = []
    ys = []
    for c in cells:
        xs.extend([c[4], c[4] + c[1]])
        ys.extend([c[5], c[5] + c[2]])

    core = read_scl_core(os.path.join(data_dir, base + ".scl"))
    if core:
        xs.extend([core[0], core[2]])
        ys.extend([core[1], core[3]])
        check(close_bbox(layer_bbox.get(10), core),
              "layer 10 bbox 与 .scl 核心区一致",
              "klayout=%s scl=%s" % (layer_bbox.get(10), core))

    if xs:
        exp = (min(xs), min(ys), max(xs), max(ys))
        bb = top.bbox()
        got = (bb.left, bb.bottom, bb.right, bb.top)
        check(all(abs(a - b) <= 1 for a, b in zip(exp, got)),
              "顶层 bbox 与 .pl/.nodes 一致",
              "klayout=%s pl=%s" % (got, exp))
    else:
        check(False, "设计中没有单元")

    print("结果:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
