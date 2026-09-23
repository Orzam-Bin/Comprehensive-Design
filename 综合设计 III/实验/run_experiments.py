"""跑完 3 个数据集 × 3 种初始布局算法，把结果收集成 CSV。

产出的文件（都在 实验/results/ 下）：
    summary.csv              —— 每个 (数据集, 算法) 一行的主表
    quadratic_convergence.csv —— 二次方程法每轮外迭代的 HPWL（收敛曲线）
    cluster_coarsening.csv   —— 聚类法每层粗化后的簇数（合并历史）

用法：
    python3 run_experiments.py               # 全跑
    python3 run_experiments.py adaptec1      # 只跑某个数据集
"""

import csv
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
CODE = os.path.abspath(os.path.join(ROOT, "..", "代码实现", "v2.0_plot"))
BIN = os.path.join(CODE, "build", "myplace")
DATA = os.path.abspath(os.path.join(ROOT, "..", "测试集", "BookShelf"))
OUT = os.path.join(ROOT, "results")

DATASETS = ["thin1", "adaptec1", "adaptec4"]
ALGOS = [
    ("random",  "--random"),
    ("quadratic", "--quad"),
    ("cluster", "--cluster"),
]


def run_one(dataset, algo, flag):
    """跑一次，返回 (指标字典, 原始 stdout)。"""
    cmd = ["/usr/bin/time", "-v", BIN, dataset + "/" + dataset + ".aux", flag, "--trace"]
    p = subprocess.run(cmd, cwd=DATA, capture_output=True, text=True)
    if p.returncode != 0:
        raise RuntimeError("%s/%s 失败：%s" % (dataset, algo, p.stderr[-2000:]))

    metrics = {"dataset": dataset, "algorithm": algo}
    in_task4 = False
    for line in p.stdout.splitlines():
        if line.strip() == "--- TASK4 ---":
            in_task4 = True
            continue
        if not in_task4:
            continue
        m = re.match(r"^(hpwl_initial|hpwl|out_of_core|time_s|outer_iterations|"
                     r"last_inner_iterations|last_residual|clusters|cluster_levels|"
                     r"hpwl_trace|cluster_trace):\s*(.*)$", line)
        if m:
            metrics[m.group(1)] = m.group(2).strip()

    m = re.search(r"Maximum resident set size \(kbytes\):\s*(\d+)", p.stderr)
    metrics["memory_mb"] = round(int(m.group(1)) / 1024.0, 1) if m else ""

    # 这些字段只在部分算法里出现，缺失时补空
    for k in ("outer_iterations", "last_inner_iterations", "last_residual",
              "clusters", "cluster_levels", "hpwl_trace", "cluster_trace"):
        metrics.setdefault(k, "")
    return metrics


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else None
    datasets = [only] if only else DATASETS
    os.makedirs(OUT, exist_ok=True)

    rows = []
    conv_rows = []
    coarse_rows = []

    for ds in datasets:
        # 随机布局是评价基准：三种算法的改善率都相对它算
        baseline = None
        for algo, flag in ALGOS:
            sys.stderr.write("跑 %s / %s ...\n" % (ds, algo))
            sys.stderr.flush()
            m = run_one(ds, algo, flag)
            if algo == "random":
                baseline = float(m["hpwl"])
            m["hpwl_initial"] = float(m["hpwl_initial"])
            m["hpwl"] = float(m["hpwl"])
            m["improve_vs_random_pct"] = (
                round((baseline - m["hpwl"]) / baseline * 100.0, 2) if baseline else 0.0)
            m["improve_vs_initial_pct"] = round(
                (m["hpwl_initial"] - m["hpwl"]) / m["hpwl_initial"] * 100.0, 2)
            rows.append(m)

            if algo == "quadratic" and m["hpwl_trace"]:
                for i, v in enumerate(m["hpwl_trace"].split()):
                    conv_rows.append({"dataset": ds, "iteration": i, "hpwl": int(v)})
            if algo == "cluster" and m["cluster_trace"]:
                for i, v in enumerate(m["cluster_trace"].split()):
                    coarse_rows.append({"dataset": ds, "level": i, "clusters": int(v)})

    def write_csv(name, fieldnames, data):
        path = os.path.join(OUT, name)
        # lineterminator 显式指定成 "\n"：csv 模块默认写 CRLF，
        # 而仓库里做了换行符归一化，CRLF 会让这些文件一直显示为「已修改」
        with open(path, "w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=fieldnames, lineterminator="\n")
            w.writeheader()
            for d in data:
                # trace 类的字段只用来拆成单独的长表，不进 summary
                w.writerow(dict((k, d.get(k, "")) for k in fieldnames))
        return path

    fields = ["dataset", "algorithm", "hpwl_initial", "hpwl", "improve_vs_random_pct",
              "improve_vs_initial_pct", "time_s", "memory_mb", "out_of_core",
              "outer_iterations", "last_inner_iterations", "last_residual",
              "clusters", "cluster_levels"]
    write_csv("summary.csv", fields, rows)
    if conv_rows:
        write_csv("quadratic_convergence.csv", ["dataset", "iteration", "hpwl"], conv_rows)
    if coarse_rows:
        write_csv("cluster_coarsening.csv", ["dataset", "level", "clusters"], coarse_rows)

    # 终端打印一张对齐的表
    print()
    print("%-9s %-10s %16s %10s %10s %8s %8s %6s" %
          ("数据集", "算法", "HPWL", "vs随机%", "vs初始%", "耗时s", "内存MB", "越界"))
    print("-" * 84)
    for r in rows:
        print("%-9s %-10s %16.0f %10.2f %10.2f %8.2f %8.1f %6s" %
              (r["dataset"], r["algorithm"], r["hpwl"], r["improve_vs_random_pct"],
               r["improve_vs_initial_pct"], float(r["time_s"]), r["memory_mb"],
               r["out_of_core"]))
    print()
    print("CSV 写在 %s" % OUT)


if __name__ == "__main__":
    main()
