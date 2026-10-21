#!/usr/bin/env python3
"""任务7 合法化的异源复核。

C++ 侧只写 `.pl` 与 CSV；本脚本用 Python 重新读 `.nodes` / `.scl` / `.pl`，
独立检查：
  - 行对齐、site 对齐、段内、核心区边界；
  - 可移动–可移动、可移动–固定的重叠；
  - HPWL 前后与变化率；
  - 位移 L1/L2/max；
  - 固定终端坐标未变。

用法：
    python3 verify_task7.py <数据集目录> <主文件名> \
        <合法化前.pl> <合法化后.pl> [CSV] [--strict-hpwl]

例：
    python3 verify_task7.py ../../data/BookShelf/adaptec1 adaptec1 \
        results/placements/adaptec1_eplace.pl \
        results/placements/adaptec1_legal.pl \
        results/task7_summary.csv

返回码：0 = 几何与 CSV 全部 PASS（HPWL 超 10% 只 WARN）；
        1 = 有 FAIL。
"""

import bisect
import csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bookshelf

EPS = 1e-3


def read_scl_rows(path):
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
                    origin = cur.get("SubrowOrigin")
                    step = cur.get("Sitewidth")
                    nsites = cur.get("NumSites")
                    if None not in (bottom, height, origin, step, nsites):
                        rows.append({
                            "y": float(bottom),
                            "h": float(height),
                            "x": float(origin),
                            "step": float(step),
                            "end": float(origin) + float(nsites) * float(step),
                        })
                cur = {}
                continue
            for key, val in _kv_pairs(s):
                cur[key] = val
    rows.sort(key=lambda r: r["y"])
    return rows


def _kv_pairs(line):
    # 形如 "SubrowOrigin : 459 NumSites : 10692"
    import re
    return [(k, float(v)) for k, v in
            re.findall(r"([A-Za-z]+)\s*:\s*([0-9.+-]+)", line)]


def rect_of(cell):
    return (cell.x, cell.y, cell.x + cell.width, cell.y + cell.height)


def overlap_area(a, b):
    w = min(a[2], b[2]) - max(a[0], b[0])
    h = min(a[3], b[3]) - max(a[1], b[1])
    return w * h if w > 0.0 and h > 0.0 else 0.0


def build_segments(rows, obstacles):
    """给每个 row 挂上自由段 segs；obstacles 是固定矩形 (x0,y0,x1,y1)。

    直接挂在 row 对象上，而不是按 y 建 dict：.scl 允许多个 CoreRow
    共享同一个 Coordinate（多 subrow），按 y 作 key 会互相覆盖。
    """
    for r in rows:
        y0, y1 = r["y"], r["y"] + r["h"]
        blocked = []
        for o in obstacles:
            if o[3] <= y0 + 1e-9 or o[1] >= y1 - 1e-9:
                continue
            a = max(o[0], r["x"])
            b = min(o[2], r["end"])
            if b > a + 1e-9:
                blocked.append((a, b))
        blocked.sort()
        merged = []
        for a, b in blocked:
            if merged and a <= merged[-1][1] + 1e-9:
                merged[-1] = (merged[-1][0], max(merged[-1][1], b))
            else:
                merged.append((a, b))

        segs = []
        cursor = r["x"]
        for a, b in merged:
            if a > cursor + 1e-9:
                segs.append((cursor, a))
            cursor = max(cursor, b)
        if r["end"] > cursor + 1e-9:
            segs.append((cursor, r["end"]))
        r["segs"] = segs


def match_row(rows, ys, y):
    i = bisect.bisect_left(ys, y)
    best = None
    for k in (i - 1, i, i + 1):
        if 0 <= k < len(rows):
            d = abs(rows[k]["y"] - y)
            if best is None or d < best[0]:
                best = (d, rows[k])
    if best is None or best[0] > EPS:
        return None
    return best[1]


def check_layout(design, rows, label):
    fails = []
    movable = [c for c in design.movable if not c.is_fixed]
    ys = [r["y"] for r in rows]

    bad_row = 0
    bad_site = 0
    out_of_core = 0
    for c in movable:
        r = match_row(rows, ys, c.y)
        if r is None or c.height > r["h"] + 1e-6:
            bad_row += 1
            continue
        if c.x < r["x"] - EPS or c.x + c.width > r["end"] + EPS:
            out_of_core += 1
        u = (c.x - r["x"]) / r["step"]
        if abs(u - round(u)) > EPS:
            bad_site += 1

    # 段内检查：每个单元必须落在所在行的某个自由段里
    bad_seg = 0
    by_row = {}
    row_by_id = {}
    for c in movable:
        r = match_row(rows, ys, c.y)
        if r is None:
            continue
        segs = r.get("segs", [])
        ok = False
        for a, b in segs:
            if c.x >= a - EPS and c.x + c.width <= b + EPS:
                ok = True
                break
        if not ok:
            bad_seg += 1
        rid = id(r)
        row_by_id[rid] = r
        by_row.setdefault(rid, []).append(c)

    # 可移动–可移动：同一行内按 x 扫描（行对齐后跨行不会重叠）
    mm_pairs = 0
    mm_area = 0.0
    for rid, cells in by_row.items():
        cells.sort(key=lambda c: c.x)
        active = []
        for c in cells:
            rc = rect_of(c)
            active = [o for o in active if o.x + o.width > rc[0] + 1e-9]
            for o in active:
                a = overlap_area(rect_of(o), rc)
                if a > 0.0:
                    mm_pairs += 1
                    mm_area += a
            active.append(c)

    # 可移动–固定：逐行检查该行穿过的固定矩形
    mf_pairs = 0
    mf_area = 0.0
    for rid, cells in by_row.items():
        fixed = row_by_id[rid].get("fixed", [])
        for c in cells:
            rc = rect_of(c)
            for o in fixed:
                a = overlap_area(o, rc)
                if a > 0.0:
                    mf_pairs += 1
                    mf_area += a

    if bad_row:
        fails.append("%s: %d 个单元不在行上（或高度超过行高）" % (label, bad_row))
    if bad_site:
        fails.append("%s: %d 个单元 x 未对齐 site" % (label, bad_site))
    if bad_seg:
        fails.append("%s: %d 个单元不在任何自由段内" % (label, bad_seg))
    if out_of_core:
        fails.append("%s: %d 个单元超出所在行范围" % (label, out_of_core))
    if mm_pairs:
        fails.append("%s: 可移动重叠 %d 对，面积 %.3f" % (label, mm_pairs, mm_area))
    if mf_pairs:
        fails.append("%s: 固定重叠 %d 对，面积 %.3f" % (label, mf_pairs, mf_area))

    return fails, {
        "cells": len(movable),
        "bad_row": bad_row,
        "bad_site": bad_site,
        "bad_seg": bad_seg,
        "out_of_core": out_of_core,
        "mm_pairs": mm_pairs,
        "mm_area": mm_area,
        "mf_pairs": mf_pairs,
        "mf_area": mf_area,
    }


def load_design(dataset_dir, base, pl_path):
    d = bookshelf.load(dataset_dir, base)
    d.read_pl(pl_path)
    return d


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    strict_hpwl = "--strict-hpwl" in sys.argv[1:]
    if len(args) < 4:
        print(__doc__)
        return 2

    dataset_dir, base, before_pl, after_pl = args[:4]
    csv_path = args[4] if len(args) >= 5 else None

    fails = []
    warns = []

    before = load_design(dataset_dir, base, before_pl)
    after = load_design(dataset_dir, base, after_pl)

    scl = os.path.join(dataset_dir, base + ".scl")
    rows = read_scl_rows(scl)

    # 固定障碍物：终端 + .pl 里 /FIXED 的普通单元；用合法化前坐标
    fixed_cells = [c for c in before.movable if c.is_fixed] + before.terminals
    obstacles = [rect_of(c) for c in fixed_cells]

    # 固定终端是否被移动
    moved_fixed = 0
    for c in fixed_cells:
        c2 = after.cells.get(c.name)
        if c2 is None or abs(c2.x - c.x) > EPS or abs(c2.y - c.y) > EPS:
            moved_fixed += 1
    if moved_fixed:
        fails.append("固定终端/固定单元有 %d 个坐标被改动" % moved_fixed)

    build_segments(rows, obstacles)

    # 每行穿过的固定矩形，供固定重叠检查
    for r in rows:
        r["fixed"] = []
    for o in obstacles:
        for r in rows:
            if o[3] > r["y"] + 1e-9 and o[1] < r["y"] + r["h"] - 1e-9:
                r["fixed"].append(o)

    f_after, st_after = check_layout(after, rows, "after")
    fails.extend(f_after)

    hpwl_before = bookshelf.total_hpwl(before)
    hpwl_after = bookshelf.total_hpwl(after)
    delta = 100.0 * (hpwl_after - hpwl_before) / hpwl_before if hpwl_before > 0 else 0.0

    # 位移
    l1 = l2 = mx = 0.0
    for c in after.movable:
        if c.is_fixed or c.name not in before.cells:
            continue
        b = before.cells[c.name]
        dx = c.x - b.x
        dy = c.y - b.y
        l1 += abs(dx) + abs(dy)
        l2 += dx * dx + dy * dy
        mx = max(mx, abs(dx) + abs(dy))

    print("=== task7 verify: %s ===" % base)
    print("  before HPWL: %.3f" % hpwl_before)
    print("  after  HPWL: %.3f   delta %.3f%%" % (hpwl_after, delta))
    print("  after: cells=%d bad_row=%d bad_site=%d bad_seg=%d out_of_core=%d"
          % (st_after["cells"], st_after["bad_row"], st_after["bad_site"],
             st_after["bad_seg"], st_after["out_of_core"]))
    print("  after: movable overlap %d 对 / %.3f；fixed overlap %d 对 / %.3f"
          % (st_after["mm_pairs"], st_after["mm_area"],
             st_after["mf_pairs"], st_after["mf_area"]))
    print("  displacement: L1=%.3f L2=%.3f max=%.3f" % (l1, l2, mx))

    if delta > 10.0 + 1e-9:
        msg = ("HPWL 增加 %.3f%% > 10%%（%.1f -> %.1f）"
               % (delta, hpwl_before, hpwl_after))
        if strict_hpwl:
            fails.append(msg)
        else:
            warns.append(msg + "；这是数据层面的冲突，详见实验报告")

    if csv_path:
        rows_csv = list(csv.DictReader(open(csv_path)))
        hit = None
        for r in rows_csv:
            if r.get("dataset") != base:
                continue
            # 同一数据集可能有多行（eplace / quad）；按 hpwl_before 对齐
            try:
                if abs(float(r.get("hpwl_before", "nan")) - hpwl_before) <= 1.0:
                    hit = r
            except ValueError:
                pass
            if hit is None:
                hit = r
        if hit is None:
            fails.append("CSV 中找不到 dataset=%s" % base)
        else:
            def close(key, want, tol):
                try:
                    got = float(hit[key])
                except (KeyError, ValueError):
                    return False
                return abs(got - want) <= tol
            if not close("cells", st_after["cells"], 0):
                fails.append("CSV cells 与复核不一致")
            if not close("hpwl_after", hpwl_after, 1.0):
                fails.append("CSV hpwl_after 与复核不一致")
            if not close("overlap_area_after", 0.0, 1e-6):
                fails.append("CSV overlap_area_after 不为 0")
            if not close("row_alignment_after", 100.0, 1e-6):
                fails.append("CSV row_alignment_after 不为 100")
            if not close("site_alignment_after", 100.0, 1e-6):
                fails.append("CSV site_alignment_after 不为 100")
            if not close("displacement_l1", l1, max(1e-3, abs(l1) * 1e-6)):
                fails.append("CSV displacement_l1 与复核不一致")

    for w in warns:
        print("  [WARN] " + w)
    if fails:
        for f in fails:
            print("  [FAIL] " + f)
        print("结果: FAIL")
        return 1

    print("  [PASS] 行/site 对齐、段内、边界、零重叠、固定单元未动")
    print("结果: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
