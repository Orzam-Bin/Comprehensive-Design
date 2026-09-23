"""独立复核一个布局结果的 HPWL。

C++ 打印的 hpwl 是程序自报的，可能和「真实几何」不符（比如位置写回了但 center 没同步）。
这个脚本用 Python 独立读 .pl 再算一遍 HPWL，两边必须一致。

用法：
    python3 verify_hpwl.py <数据集目录> <主文件名> <pl 文件> [C++ 自报的 hpwl]
"""

import os
import sys

import bookshelf


def centers_from_pl(design, pl_path):
    centers = {}
    with open(pl_path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#") or line.startswith("UCLA"):
                continue
            toks = line.split()
            if len(toks) < 4:
                continue
            cell = design.cells.get(toks[0])
            if cell is None:
                continue
            centers[toks[0]] = (float(toks[1]) + cell.width * 0.5,
                                float(toks[2]) + cell.height * 0.5)
    return centers


def hpwl_of(design, centers):
    total = 0.0
    for pins in design.nets.values():
        valid = [p for p in pins if p[0] is not None]
        if len(valid) < 2:
            continue
        xs, ys = [], []
        for cell, ox, oy in valid:
            c = centers.get(cell.name)
            if c is None:
                c = cell.center
            xs.append(c[0] + ox)
            ys.append(c[1] + oy)
        total += (max(xs) - min(xs)) + (max(ys) - min(ys))
    return total


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        sys.exit(2)
    data_dir, base, pl_path = sys.argv[1], sys.argv[2], sys.argv[3]
    if not os.path.exists(os.path.join(data_dir, base + ".nodes")):
        cand = os.path.join(data_dir, base)
        if os.path.exists(os.path.join(cand, base + ".nodes")):
            data_dir = cand

    design = bookshelf.load(data_dir, base)
    centers = centers_from_pl(design, pl_path)
    got = hpwl_of(design, centers)

    print("数据集 %s，布局文件 %s" % (base, pl_path))
    print("  写出的单元数: %d（应覆盖全部单元）" % len(centers))
    print("  Python 独立算得 HPWL: %.1f" % got)
    if len(sys.argv) >= 5:
        expect = float(sys.argv[4])
        print("  C++ 自报 HPWL     : %.1f" % expect)
        diff = abs(got - expect) / max(abs(expect), 1e-30)
        print("  相对偏差          : %.3g" % diff)
        ok = diff < 1e-6
        print("\n  ✅ PASS：HPWL 自报值可信" if ok else "\n  ❌ FAIL：自报值与几何不符")
        sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
