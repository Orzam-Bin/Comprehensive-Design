"""独立验证二次方程布局：与 C++ 走完全不同的一条路。

C++ 侧的做法是把「最小化线长能量」推成一个线性方程组 A x = b 再解它。
这个脚本**不构造任何矩阵**，而是直接拿原始能量函数

    E(X) = Σ_网络 Σ_引脚对 w·( (c_a + o_p) - (c_b + o_q) )²  +  eps·Σ‖c_i - 核心中心‖²

丢给通用数值优化器（BFGS）去最小化，得到一组「参考位置」。

然后用这**同一个能量函数**去评价 C++ 给出的位置：

  - 如果 C++ 的 A/b 推导把某个符号写反了，线性方程组的解会跑到能量的
    鞍点或极大点上去，E(C++) 会明显大于 E(Python)，或者 HPWL 反而更差；
  - 如果 C++ 求解器收敛到了错误的地方（比如线性求解没解到位），
    E(C++) 也会偏大。

用 E 同时评价两个候选解，比只比 HPWL 更严格：HPWL 只是能量的一个代理指标，
可能碰巧接近，而能量的差值是实打实的。

注意关闭边界裁剪（--no-clip）与重加权（--no-reweight），
这样 C++ 解的就是和这里完全相同的**无约束、均匀权重**问题。

用法：
    python3 verify_quadratic.py ../测试集/BookShelf thin1
"""

import os
import subprocess
import sys

import numpy as np
from scipy.optimize import minimize

import bookshelf

EPS_ANCHOR = 1e-3          # 与 C++ QuadraticOptions::anchorEpsilon 保持一致
ROOT = os.path.dirname(os.path.abspath(__file__))


# ---------------------------------------------------------------------------
# .scl 解析：独立算出核心区域，顺带验证 C++ 的 chipRegion
# ---------------------------------------------------------------------------
def read_core_region(data_dir, base):
    lo_x = lo_y = hi_x = hi_y = None
    cur = {}
    with open(os.path.join(data_dir, base + ".scl")) as f:
        for line in f:
            s = line.strip()
            if not s or s.startswith("#") or s.startswith("UCLA"):
                continue                      # 注释行里也有 ':'，不跳过会解析炸
            if s.startswith("CoreRow"):
                cur = {}
                continue
            if s == "End":
                if "SubrowOrigin" in cur and "Coordinate" in cur:
                    x0, y0 = cur["SubrowOrigin"], cur["Coordinate"]
                    x1 = x0 + cur["NumSites"] * cur["Sitewidth"]
                    y1 = y0 + cur["Height"]
                    lo_x = x0 if lo_x is None else min(lo_x, x0)
                    lo_y = y0 if lo_y is None else min(lo_y, y0)
                    hi_x = x1 if hi_x is None else max(hi_x, x1)
                    hi_y = y1 if hi_y is None else max(hi_y, y1)
                cur = {}
                continue
            # 一行里可能有多个 "key : value"，以 ':' 为锚点逐段取
            segs = s.split(":")
            key = segs[0].strip()
            for seg in segs[1:]:
                toks = seg.split()
                if not toks:
                    key = None
                    continue
                if key:
                    cur[key] = float(toks[0])
                # 若该段后面还跟着词，最后一个词是下一对的 key
                key = toks[-1] if len(toks) > 1 else None
    return (lo_x, lo_y, hi_x, hi_y)


# ---------------------------------------------------------------------------
# 能量函数
# ---------------------------------------------------------------------------
def build_energy(design, core_center):
    movable = design.movable
    slot = dict((c.name, i) for i, c in enumerate(movable))
    M = len(movable)

    # 预展开成引脚对列表： (cell_a, ox_a, oy_a, ia, cell_b, ox_b, oy_b, ib, w)
    pairs = []
    for pins in design.nets.values():
        valid = [p for p in pins if p[0] is not None]
        if len(valid) < 2:
            continue
        w = 1.0 / (len(valid) - 1)      # 均匀 clique 权重：每单元在该网上分到 1
        for i in range(len(valid)):
            for j in range(i + 1, len(valid)):
                ca, oxa, oya = valid[i]
                cb, oxb, oyb = valid[j]
                ia = slot.get(ca.name, -1)
                ib = slot.get(cb.name, -1)
                if ia < 0 and ib < 0:
                    continue                 # 都是终端 → 常数，不影响极值点
                if ia >= 0 and ia == ib:
                    continue                 # 同一单元 → 没有自由度
                pairs.append((ca, oxa, oya, ia, cb, oxb, oyb, ib, w))

    cx0, cy0 = core_center

    def energy(z):
        cx = z[:M]
        cy = z[M:]
        E = 0.0
        for ca, oxa, oya, ia, cb, oxb, oyb, ib, w in pairs:
            ax = (cx[ia] if ia >= 0 else ca.center[0]) + oxa
            bx = (cx[ib] if ib >= 0 else cb.center[0]) + oxb
            ay = (cy[ia] if ia >= 0 else ca.center[1]) + oya
            by = (cy[ib] if ib >= 0 else cb.center[1]) + oyb
            E += w * ((ax - bx) ** 2 + (ay - by) ** 2)
        E += EPS_ANCHOR * float(np.sum((cx - cx0) ** 2 + (cy - cy0) ** 2))
        return E

    return energy, pairs, slot, M


def hpwl_of_centers(design, centers):
    """按给定的中心坐标重算总 HPWL。centers: name -> (cx, cy)"""
    total = 0.0
    for pins in design.nets.values():
        valid = [p for p in pins if p[0] is not None]
        if len(valid) < 2:
            continue
        xs, ys = [], []
        for cell, ox, oy in valid:
            cx, cy = centers.get(cell.name, cell.center)
            xs.append(cx + ox)
            ys.append(cy + oy)
        total += (max(xs) - min(xs)) + (max(ys) - min(ys))
    return total


def read_pl_centers(path, design):
    """读 C++ 写出的 .pl，换算成中心坐标。"""
    centers = {}
    with open(path) as f:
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


def run_cpp(data_dir, base, extra_args, save_path=None):
    binary = os.path.abspath(os.path.join(ROOT, "..", "代码实现", "v2.0_plot", "build", "myplace"))
    cwd = os.path.abspath(os.path.join(ROOT, "..", "测试集", "BookShelf"))
    cmd = [binary, base + "/" + base + ".aux"] + list(extra_args)
    if save_path:
        cmd += ["--save", save_path]
    out = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError("C++ 退出码 %d\n%s" % (out.returncode, out.stderr))
    res, in_task4 = {}, False
    for line in out.stdout.splitlines():
        if line.strip() == "--- TASK4 ---":
            in_task4 = True
            continue
        if in_task4 and ":" in line:
            k, v = line.split(":", 1)
            res[k.strip()] = v.strip()
    return res


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    data_dir, base = sys.argv[1], sys.argv[2]
    # 允许传 BookShelf/ 或 BookShelf/thin1/ 两种写法
    if not os.path.exists(os.path.join(data_dir, base + ".nodes")):
        cand = os.path.join(data_dir, base)
        if os.path.exists(os.path.join(cand, base + ".nodes")):
            data_dir = cand

    design = bookshelf.load(data_dir, base)
    region = read_core_region(data_dir, base)
    core_center = ((region[0] + region[2]) / 2.0, (region[1] + region[3]) / 2.0)

    energy, pairs, slot, M = build_energy(design, core_center)

    print("数据集 %s" % base)
    print("  可移动单元 %d，网络 %d，参与约束的引脚对 %d" % (M, len(design.nets), len(pairs)))
    print("  核心区域 (%.0f,%.0f)~(%.0f,%.0f)，中心 (%.1f,%.1f)"
          % (region[0], region[1], region[2], region[3], core_center[0], core_center[1]))

    # ---- 路径一：Python 对原始能量做数值优化 ----
    z0 = np.array([core_center[0]] * M + [core_center[1]] * M)
    opt = minimize(energy, z0, method="BFGS", options={"gtol": 1e-10, "maxiter": 20000})
    py_centers = dict((design.movable[i].name, (opt.x[i], opt.x[M + i]))
                      for i in range(M))
    py_E = energy(opt.x)
    py_hpwl = hpwl_of_centers(design, py_centers)

    # ---- 路径二：C++ 解线性方程组（关掉重加权与裁剪，问题完全相同）----
    tmp_pl = "/tmp/verify_quad_%s.pl" % base
    cpp = run_cpp(data_dir, base, ["--quad", "--no-reweight", "--no-clip"], save_path=tmp_pl)
    cpp_centers = read_pl_centers(tmp_pl, design)

    # 用**同一个** Python 能量函数评价 C++ 的位置
    cpp_z = np.zeros(2 * M)
    for i, cell in enumerate(design.movable):
        cx, cy = cpp_centers[cell.name]
        cpp_z[i] = cx
        cpp_z[M + i] = cy
    cpp_E = energy(cpp_z)
    cpp_hpwl_py = hpwl_of_centers(design, cpp_centers)

    print()
    print("                    %-18s %-18s" % ("能量 E", "HPWL"))
    print("  Python 数值优化   %-18.6f %-18.1f" % (py_E, py_hpwl))
    print("  C++ 解方程组      %-18.6f %-18.1f" % (cpp_E, cpp_hpwl_py))
    print("  C++ 自报 HPWL     %-18s %-18s" % ("-", cpp.get("hpwl")))

    # 位置逐单元比对
    max_dev = 0.0
    for name, (cx, cy) in py_centers.items():
        cc = cpp_centers.get(name)
        if cc is None:
            continue
        max_dev = max(max_dev, abs(cx - cc[0]), abs(cy - cc[1]))

    print()
    print("  两解最大坐标偏差 : %.6g" % max_dev)
    print("  能量相对差       : %.3g" % ((cpp_E - py_E) / max(abs(py_E), 1e-30)))

    # 判定：C++ 的能量不应比「数值最优」高出可察觉的量
    rel_E = (cpp_E - py_E) / max(abs(py_E), 1e-30)
    ok = rel_E < 1e-6 and max_dev < 1e-2
    print()
    print("  ✅ PASS：C++ 与独立数值优化落到同一最优解" if ok
          else "  ❌ FAIL：两条路径不一致，A/b 的推导或求解有问题")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
