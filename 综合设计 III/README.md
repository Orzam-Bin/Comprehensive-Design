# 综合设计 III：物理设计（布局）项目

本目录是《综合设计 III》的完整工程，按 **`code/`（代码、数据、实验）** 与
**`docs/`（指引、过程文档、课堂测试）** 两部分组织。

## 目录结构

```text
综合设计 III/
├── README.md
├── code/
│   ├── CMakeLists.txt          # 顶层构建入口
│   ├── src/                    # C++ 源码
│   │   ├── Common/
│   │   ├── PlaceData/
│   │   ├── MyPlace/
│   │   ├── Plot/
│   │   └── main.cpp
│   ├── tests/
│   │   ├── unit/               # task4/5/6/7 单元测试
│   │   └── classroom/          # 课堂测试1 回归（verify.sh + expected）
│   ├── third_party/CImg/       # 只保留 CImg.h 与许可证
│   ├── data/BookShelf/         # thin1 / adaptec1 / adaptec4
│   ├── experiments/
│   │   ├── scripts/            # 批量实验、复核、绘图脚本
│   │   ├── figures/            # 最终 PNG 图集
│   │   ├── results/            # CSV、placement、元数据
│   │   └── logs/               # 运行日志（忽略）
│   └── build/                  # 本地构建（忽略）
└── docs/
    ├── README.md               # 文档索引
    ├── 任务指引/                # 课程指引（只读）
    ├── 过程文档/
    │   ├── 任务1/               # 任务1 文档
    │   ├── 任务2-3/             # 解析器与项目流程
    │   ├── 任务4/               # 初始布局
    │   ├── 任务5/               # ePlace 全局布局
    │   ├── 任务6/               # 可视化 / GDSII
    │   └── 任务7/               # Abacus 合法化
    └── 课堂测试/                # 课堂测试1 PDF
```

## 快速开始

```bash
# 构建 + 单元测试
cmake -S code -B code/build
cmake --build code/build -j4
(cd code/build && ctest --output-on-failure)

# 默认输出必须与课堂测试1 逐字符一致
bash code/tests/classroom/verify.sh

# 任务7：三数据集合法化 + 前后对比图 + 独立复核（约 2 分 15 秒）
bash code/experiments/scripts/run_task7.sh

# 只复核已有结果
bash code/experiments/scripts/run_task7.sh --check
```

单数据集示例（在数据目录下运行）：

```bash
cd code/data/BookShelf
../../build/myplace adaptec1/adaptec1.aux \
    --eplace --eplace-init quad --max-iter 200 \
    --legalize \
    --save ../../experiments/results/placements/adaptec1_legal.pl \
    --plot ../../experiments/figures/task7/adaptec1_legal.bmp \
    --plot-stage legal
```

## 任务状态

| 任务 | 内容 | 状态 |
|---|---|---|
| 任务1 | 远程开发 | ✅ |
| 任务2–3 | BookShelf 解析、课堂测试1 回归 | ✅ |
| 任务4 | HPWL、随机/聚类/二次方程布局 | ✅ |
| 任务5 | ePlace 全局布局（DCT、密度梯度、NAG） | ✅（HPWL/τ 口径见下） |
| 任务6 | CImg 可视化、GDSII/KLayout | ✅ |
| 任务7 | Abacus 合法化（行/site 对齐、零重叠、避障） | ✅ 几何验收；HPWL 口径待确认 |

### 已知验收口径冲突

- **任务5**：ePlace 相对二次方程初值的 HPWL 增加 35.5% / 69.0%，
  τ 未降到 0.1；原因是固定终端占掉核心区 43%–49%。详见
  [任务5-实验报告](docs/过程文档/任务5/任务5-实验报告.md)。
- **任务7**：几何指标（零重叠、100% 行/site 对齐、边界内、固定终端未动）
  全部通过；但 HPWL 增加 +95.8% / +626.3% / +460.3%。
  三种独立对照表明当前 ePlace 输入下 ≤10% 不可达。详见
  [任务7-实验报告](docs/过程文档/任务7/任务7-实验报告.md)。

## 生成物与版本控制

- 源码、文档、最终 PNG、CSV 保留；
- `code/build/`、`Testing/`、`__pycache__/`、
  `code/experiments/results/placements/`、`code/experiments/logs/`、
  `code/experiments/figures/task*/bmp/`、`code/experiments/figures/task6/gds/`
  由 `.gitignore` 忽略，可随时重建；
- `third_party/CImg/` 只保留 `CImg.h`、许可证与 README，不携带
  examples/html/plugins（项目只写 BMP，不链接额外格式库）。

## 相关入口

- 项目总结报告：[docs/项目总结/项目总结报告.md](docs/项目总结/项目总结报告.md)
- 代码工程说明：[code/README.md](code/README.md)
- 实验脚本索引：[code/experiments/README.md](code/experiments/README.md)
- 文档索引：[docs/README.md](docs/README.md)
