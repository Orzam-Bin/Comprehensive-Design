#!/usr/bin/env python3
"""任务6 绘图的异源复核。

C++ 侧只输出 --plot-meta 文本，本脚本用 Python 重新读 .nodes / .pl / .scl，
独立算一遍绘图范围、scale 和采样点像素坐标，再用 Pillow 检查图上的采样点。

用法：
    python3 verify_task6.py <数据集目录> <主文件名> <pl文件> <meta文件> <图片>

例：
    python3 verify_task6.py ../../data/BookShelf/adaptec1 adaptec1 \
        results/placements/adaptec1_quad.pl \
        results/task6_adaptec1_quad.meta \
        figures/task6/adaptec1_quad.bmp
"""

import math
import os
import re
import sys

import bookshelf


def read_scl_core(path):
    """按 C++ ReadSCLFile 的口径算核心区域。"""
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

    llx = min(r[0] for r in rows)
    lly = min(r[1] for r in rows)
    urx = max(r[2] for r in rows)
    ury = max(r[3] for r in rows)
    return (llx, lly, urx, ury)


def read_meta(path):
    meta = {}
    samples = []
    with open(path) as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            key = p[0]
            if key == "version":
                meta["version"] = p[1]
            elif key in ("dataset", "stage"):
                meta[key] = p[1]
            elif key in ("image", "bounds", "core", "margin"):
                meta[key] = [float(x) for x in p[1:]]
            elif key == "scale":
                meta["scale"] = float(p[1])
            elif key == "counts":
                meta["counts"] = dict(zip(p[1::2], [int(x) for x in p[2::2]]))
            elif key in ("node", "terminal"):
                # node <idx> <x> <y> <px> <py> <type>
                samples.append({
                    "kind": key,
                    "idx": int(p[1]),
                    "x": float(p[2]),
                    "y": float(p[3]),
                    "px": int(p[4]),
                    "py": int(p[5]),
                    "type": p[6],
                })
    return meta, samples


def round_half_up(v):
    return int(math.floor(v + 0.5))


def expected_bounds(design, core):
    llx, lly, urx, ury = core
    for c in design.movable + design.terminals:
        llx = min(llx, c.x)
        lly = min(lly, c.y)
        urx = max(urx, c.x + c.width)
        ury = max(ury, c.y + c.height)
    return (llx, lly, urx, ury)


def main():
    if len(sys.argv) != 6:
        print("用法: python3 verify_task6.py <数据集目录> <主文件名> "
              "<pl文件> <meta文件> <图片>")
        return 2

    data_dir, base, pl_file, meta_file, image_file = sys.argv[1:6]

    ok = True

    def check(cond, msg, detail=""):
        nonlocal ok
        if cond:
            print("  [PASS] " + msg)
        else:
            ok = False
            print("  [FAIL] " + msg + (("  " + detail) if detail else ""))

    # ---- 独立解析设计（只读 nodes/pl，不读 nets，避免百万引脚的开销） ----
    design = bookshelf.Design()
    design.read_nodes(os.path.join(data_dir, base + ".nodes"))
    design.read_pl(pl_file)
    core = read_scl_core(os.path.join(data_dir, base + ".scl"))
    if core is None:
        print("[FAIL] 找不到 .scl 核心区域")
        return 1

    meta, samples = read_meta(meta_file)

    print("== 任务6 复核: %s / %s ==" % (meta.get("dataset", "?"),
                                         meta.get("stage", "?")))

    check(meta.get("version") == "1", "meta 版本为 1")
    check(meta.get("counts", {}).get("nodes") == len(design.movable),
          "节点数与 .nodes 一致",
          "meta=%s python=%s" % (meta.get("counts", {}).get("nodes"),
                                 len(design.movable)))
    check(meta.get("counts", {}).get("terminals") == len(design.terminals),
          "终端数与 .nodes 一致",
          "meta=%s python=%s" % (meta.get("counts", {}).get("terminals"),
                                 len(design.terminals)))

    # ---- 范围 ----
    exp = expected_bounds(design, core)
    got = tuple(meta["bounds"])
    check(max(abs(a - b) for a, b in zip(exp, got)) < 1e-6,
          "绘图范围 = 核心 ∪ 节点 ∪ 终端",
          "python=%s meta=%s" % (exp, got))

    # ---- scale 与画布 ----
    W, H = meta["image"]
    mx, my = meta["margin"]
    bw = exp[2] - exp[0]
    bh = exp[3] - exp[1]
    exp_scale = (W - 2 * mx) / bw
    check(abs(meta["scale"] - exp_scale) < 1e-9,
          "scale 与 (W - 2*margin) / 范围宽 一致",
          "python=%.12f meta=%.12f" % (exp_scale, meta["scale"]))
    exp_h = round_half_up(bh * meta["scale"] + 2 * my)
    check(abs(H - exp_h) <= 1,
          "画布高由宽高比推出",
          "python=%d meta=%d" % (exp_h, H))

    # ---- 采样点像素坐标 ----
    bad = 0
    checked = 0
    for s in samples:
        cells = design.movable if s["kind"] == "node" else design.terminals
        if s["idx"] >= len(cells):
            bad += 1
            continue
        c = cells[s["idx"]]
        if abs(c.x - s["x"]) > 1e-4 or abs(c.y - s["y"]) > 1e-4:
            bad += 1
            continue

        exp_px = round_half_up((c.x - exp[0]) * meta["scale"] + mx)
        exp_py = round_half_up((exp[3] - c.y) * meta["scale"] + my)
        checked += 1
        if abs(exp_px - s["px"]) > 1 or abs(exp_py - s["py"]) > 1:
            bad += 1
            if bad <= 5:
                print("         sample %s %d: python=(%d,%d) meta=(%d,%d)"
                      % (s["kind"], s["idx"], exp_px, exp_py, s["px"], s["py"]))

    check(bad == 0, "采样点像素坐标与 Python 重算一致",
          "bad=%d/%d" % (bad, checked))

    # ---- 图像 ----
    try:
        from PIL import Image
        img = Image.open(image_file).convert("RGB")
    except Exception as e:  # noqa: BLE001
        check(False, "Pillow 能打开图像", str(e))
        return 1

    check(img.size == (int(W), int(H)), "图像尺寸与 meta 一致",
          "python=%s meta=%s" % (img.size, (int(W), int(H))))

    # 采样点不能落在背景/核心底色/行带上（说明对象确实画出来了）。
    # 靠近四边的点容易被标题/图例/边框覆盖，跳过。
    background = (255, 255, 255)
    core_color = (242, 245, 249)
    row_color = (232, 236, 241)
    edge = 50
    drawn = 0
    visible = 0
    for s in samples:
        if s["px"] < edge or s["py"] < edge or \
           s["px"] > W - edge or s["py"] > H - edge:
            continue
        visible += 1

        # 采样点是变换后的左下角四舍五入，未必正好落在“最小 1 px”
        # 的矩形里；在 ±3 px 邻域内找对象颜色更稳。
        found = False
        for dy in range(-3, 4):
            for dx in range(-3, 4):
                x = int(s["px"]) + dx
                y = int(s["py"]) + dy
                if x < 0 or y < 0 or x >= W or y >= H:
                    continue
                p = img.getpixel((x, y))
                if p not in (background, core_color, row_color):
                    found = True
                    break
            if found:
                break
        if found:
            drawn += 1

    if visible:
        check(drawn == visible, "采样点在图上可见",
              "visible=%d drawn=%d" % (visible, drawn))
    else:
        print("  [SKIP] 采样点都在边缘，跳过颜色检查")

    print("结果:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
