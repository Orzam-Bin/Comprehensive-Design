#!/usr/bin/env python3
"""任务6 可选 GDSII 导出的独立复核。

不调用 C++ 侧任何解析代码：自己读 BookShelf 的 .nodes/.pl/.scl，
再按 GDSII 流格式逐条解析记录，检查：

  1. HEADER / UNITS / ENDLIB 是否正确；
  2. BOUNDARY 数量 = 单元数 + 终端数 + 1（核心区）；
  3. 层号 1/3/10 的数量；
  4. 每个多边形 5 个点且首尾闭合；
  5. 每个 BOUNDARY 的坐标与 .pl 中对应单元一致（抽样全部逐条比对）；
  6. 核心区边框与 .scl 一致。

用法：
    python3 verify_gdsii.py <file.gds> <数据集目录> <主文件名> <pl文件>

例：
    python3 verify_gdsii.py figures/task6/adaptec1_eplace.gds \
        ../../data/BookShelf/adaptec1 adaptec1 \
        results/placements/adaptec1_eplace.pl
"""

import math
import os
import re
import sys
from collections import Counter

import bookshelf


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


def gds_real(b):
    v = int.from_bytes(b, "big")
    sign = -1.0 if (v >> 63) else 1.0
    exp = (v >> 56) & 0x7F
    mant = v & ((1 << 56) - 1)
    return sign * mant / float(1 << 56) * (16.0 ** (exp - 64))


def records(buf):
    pos = 0
    while pos < len(buf):
        if pos + 4 > len(buf):
            raise ValueError("截断的记录头 @%d" % pos)
        length = int.from_bytes(buf[pos:pos + 2], "big")
        if length < 4 or pos + length > len(buf):
            raise ValueError("非法记录长度 %d @%d" % (length, pos))
        yield buf[pos + 2], buf[pos + 3], buf[pos + 4:pos + length]
        pos += length


def main():
    if len(sys.argv) != 5:
        print("用法: python3 verify_gdsii.py <file.gds> <数据集目录> "
              "<主文件名> <pl文件>")
        return 2

    gds_path, data_dir, base, pl_file = sys.argv[1:5]

    design = bookshelf.Design()
    design.read_nodes(os.path.join(data_dir, base + ".nodes"))
    design.read_pl(pl_file)
    core = read_scl_core(os.path.join(data_dir, base + ".scl"))
    if core is None:
        print("[FAIL] 找不到 .scl 核心区域")
        return 1

    cells = [c for c in (design.movable + design.terminals)
             if c.width > 0 and c.height > 0]

    ok = True

    def check(cond, msg, detail=""):
        nonlocal ok
        if cond:
            print("  [PASS] " + msg)
        else:
            ok = False
            print("  [FAIL] " + msg + (("  " + detail) if detail else ""))

    buf = open(gds_path, "rb").read()
    check(len(buf) > 0, "GDSII 文件非空", "%d bytes" % len(buf))

    version = None
    units = None
    last_type = None
    layer_counts = Counter()
    boundaries = 0
    core_poly = None
    cell_idx = 0
    coord_bad = 0
    polygon_bad = 0

    in_boundary = False
    cur_layer = None
    cur_xy = None

    for rtype, _dtype, data in records(buf):
        last_type = rtype

        if rtype == 0x00 and len(data) >= 2:
            version = int.from_bytes(data[:2], "big", signed=True)
        elif rtype == 0x03 and len(data) >= 16:
            units = (gds_real(data[:8]), gds_real(data[8:16]))
        elif rtype == 0x08:
            in_boundary = True
            cur_layer = None
            cur_xy = None
        elif rtype == 0x0D and len(data) >= 2:
            cur_layer = int.from_bytes(data[:2], "big", signed=True)
        elif rtype == 0x10 and in_boundary:
            n = len(data) // 8
            cur_xy = [(int.from_bytes(data[i * 8:i * 8 + 4], "big", signed=True),
                       int.from_bytes(data[i * 8 + 4:i * 8 + 8], "big", signed=True))
                      for i in range(n)]
        elif rtype == 0x11 and in_boundary:
            boundaries += 1
            layer_counts[cur_layer] += 1

            if cur_xy is None or len(cur_xy) != 5 or cur_xy[0] != cur_xy[-1]:
                polygon_bad += 1
            elif cur_layer == 10:
                core_poly = cur_xy
            elif cur_layer in (1, 2, 3):
                if cell_idx >= len(cells):
                    coord_bad += 1
                else:
                    c = cells[cell_idx]
                    want = [(round_half_up(c.x), round_half_up(c.y)),
                            (round_half_up(c.x + c.width), round_half_up(c.y)),
                            (round_half_up(c.x + c.width),
                             round_half_up(c.y + c.height)),
                            (round_half_up(c.x), round_half_up(c.y + c.height))]
                    got = cur_xy[:4]
                    if got != want:
                        coord_bad += 1
                        if coord_bad <= 3:
                            print("         cell %d: gds=%s pl=%s"
                                  % (cell_idx, got, want))
                cell_idx += 1

            in_boundary = False
            cur_layer = None
            cur_xy = None

    check(version == 600, "HEADER 版本 = 600", "got=%s" % version)
    check(units is not None and abs(units[0] - 0.001) < 1e-12 and
          abs(units[1] - 1e-9) < 1e-20,
          "UNITS = (0.001, 1e-9)", "got=%s" % (units,))
    check(last_type == 0x04, "最后一条记录为 ENDLIB")

    expected = len(cells) + 1
    check(boundaries == expected, "BOUNDARY 数量正确",
          "gds=%d expected=%d" % (boundaries, expected))
    check(layer_counts[1] + layer_counts[2] == len(design.movable),
          "layer 1/2 数量 = 可移动单元数",
          "gds=%d cells=%d" % (layer_counts[1] + layer_counts[2],
                               len(design.movable)))
    check(layer_counts[3] == len(design.terminals),
          "layer 3 数量 = 终端数",
          "gds=%d terms=%d" % (layer_counts[3], len(design.terminals)))
    check(layer_counts[10] == 1, "layer 10 核心区边框唯一")
    check(polygon_bad == 0, "所有多边形 5 点且首尾闭合",
          "bad=%d" % polygon_bad)
    check(coord_bad == 0, "所有 BOUNDARY 坐标与 .pl 一致",
          "bad=%d/%d" % (coord_bad, len(cells)))

    if core_poly is not None:
        want_core = ((round_half_up(core[0]), round_half_up(core[1])),
                     (round_half_up(core[2]), round_half_up(core[1])),
                     (round_half_up(core[2]), round_half_up(core[3])),
                     (round_half_up(core[0]), round_half_up(core[3])))
        check(tuple(core_poly[:4]) == want_core, "核心区边框与 .scl 一致",
              "gds=%s scl=%s" % (core_poly[:4], want_core))
    else:
        check(False, "找到核心区边框")

    print("结果:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


def round_half_up(v):
    return int(math.floor(v + 0.5))


if __name__ == "__main__":
    sys.exit(main())
