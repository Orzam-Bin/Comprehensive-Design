# 实验目录说明

这里放任务4–7 的批量脚本、图集、结果 CSV 与日志。C++ 工程在 `../`（`code/`）；本目录的脚本只负责调用它、转换图片和独立复核。

## 共享工具

| 文件 | 作用 |
|---|---|
| `scripts/bookshelf.py` | 独立的 Python BookShelf 解析器（异源对照，不复用 C++） |

## 按任务索引

### 任务4：初始布局

| 文件 | 作用 |
|---|---|
| `scripts/run_experiments.py` | 随机 / 聚类 / 二次方程三算法的批量实验 |
| `scripts/plot_results.py` | HPWL 对比、收敛、聚类粗化、时间/内存图 |
| `scripts/verify_quadratic.py` | 二次方程解与独立数值优化对照 |
| `scripts/verify_hpwl.py` | 从 `.pl` 独立重算 HPWL |

### 任务5：ePlace 全局布局

| 文件 | 作用 |
|---|---|
| `scripts/run_task5.sh` | 三数据集 ePlace 实验、CSV、trace 日志 |
| `scripts/run_task5_sensitivity.sh` | λ / γ / targetDensity 参数敏感性 |
| `scripts/verify_task5.py` | 独立重算 HPWL、τ、DCT/梯度对照 |
| `scripts/plot_task5.py` | HPWL/τ 收敛、λ 轨迹、汇总柱状图 |

### 任务6：布局可视化与 GDSII

| 文件 | 作用 |
|---|---|
| `scripts/run_task6.sh` | 三数据集 × 三阶段批量出图（BMP→PNG） |
| `scripts/convert_bmp.py` | CImg BMP → PNG（Pillow，仅开发期） |
| `scripts/verify_task6.py` | 重算绘图范围/scale/像素颜色 |
| `scripts/verify_gdsii.py` | 独立解析 GDSII BOUNDARY |
| `scripts/klayout_check.py` / `scripts/run_klayout_check.sh` | 用 KLayout 复核 GDSII（可选） |

### 任务7：Abacus 合法化

| 文件 | 作用 |
|---|---|
| `scripts/run_task7.sh` | 三数据集合法化、前后对比图、CSV、独立复核 |
| `scripts/verify_task7.py` | 重算行/site 对齐、重叠、HPWL、位移 |
| `scripts/plot_task7.py` | 前后并排图、HPWL/位移/重叠汇总图 |

## 常用命令

```bash
# 任务5
bash code/experiments/scripts/run_task5.sh

# 任务6（可选导出 GDSII）
TASK6_GDS=1 bash code/experiments/scripts/run_task6.sh

# 任务7
bash code/experiments/scripts/run_task7.sh
bash code/experiments/scripts/run_task7.sh --check

# 只跑部分数据集（保留 CSV 里其他数据集的行）
TASK7_DATASETS="thin1 adaptec1" bash code/experiments/scripts/run_task7.sh
```

## 输出布局

```text
code/experiments/
├── figures/
│   ├── task5_*.png            任务5 图表
│   ├── task6/*.png            任务6 图集（BMP/GDS 中间物被忽略）
│   └── task7/*.png            任务7 前后对比与汇总图
├── results/
│   ├── *.csv                  各任务指标
│   ├── placements/*.pl        布局结果（忽略，可重建）
│   └── task6_meta/、task7_meta/  绘图/合法化元数据（忽略）
└── logs/                      运行日志（忽略）
```

`figures/task6/bmp/`、`figures/task6/gds/`、`figures/task7/bmp/`
是中间产物，删除后重新跑对应脚本即可生成；不要把它们提交进 Git。
`results/placements/` 保留是为了让 `--check` 和文档中的对比可直接复现，
删除后需要重跑任务5/7。

## 脚本约定

- 所有脚本都从本目录推导仓库根，不依赖当前工作目录；
- Python 统一用 `python3`，不引入新依赖（matplotlib/Pillow 仅用于开发期出图）；
- 所有实验用固定种子/固定输入，可重复；
- 失败时脚本返回非零，便于 CI/课堂检查。
