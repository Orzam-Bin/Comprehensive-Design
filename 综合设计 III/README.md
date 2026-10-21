# 综合设计 III：物理设计（布局）项目

本目录是《综合设计 III》的完整工程，按 **`code/`（代码、数据、实验）** 与
**`docs/`（指引、过程文档、课堂测试）** 两部分组织。

## 项目范围

本项目实际实现的是一条完整的 **BookShelf → 布局** 流水线：

1. 解析 BookShelf 数据（`.aux/.scl/.nodes/.nets/.pl`，`.wts` 仅识别文件名）；
2. 计算 HPWL，并实现随机、聚类、二次方程三种初始布局；
3. ePlace 全局布局（Bin 密度、DCT 泊松求解、LSE 线长、NAG）；
4. Abacus 合法化（行/自由段、site 对齐、零重叠、避障）；
5. 可视化（BMP/PNG）与 GDSII 导出。

课程指引中提到的 DEF/LEF 解析**不在本仓库范围内**；本项目只做 BookShelf。
布线、时钟树、时序/功耗分析、DRC/LVS、图形界面也不在范围内。

## 目录结构

```text
综合设计 III/
├── README.md
├── code/
│   ├── CMakeLists.txt          # 顶层构建入口
│   ├── src/                    # C++ 源码
│   │   ├── Common/             # 公共类型：坐标、矩形、Module/Pin/Net/SiteRow
│   │   ├── PlaceData/          # BookShelf 六类文件解析与 PlaceData 容器
│   │   ├── MyPlace/            # 布局算法：HPWL、任务4/5/7
│   │   ├── Plot/               # 任务6：坐标变换、BMP 渲染、GDSII 导出
│   │   └── main.cpp            # 命令行入口与各任务执行顺序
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
    ├── 课堂测试/                # 课堂测试1 PDF
    └── 项目总结/                # 总结报告与图集
```

## 环境要求

- Linux（Ubuntu 20.04 已验证）、C++11 编译器、CMake 3.5+：
  `sudo apt install build-essential cmake`；
- FFTW3 开发包（任务5 的 DCT，必需）：
  `sudo apt install libfftw3-dev`；
- X11 开发包（CImg 链接需要）：
  `sudo apt install libx11-dev`；
- CImg 已随仓库提供（`code/third_party/CImg/`），无需安装；
- 可选：Python 3 + matplotlib/Pillow（实验出图与 BMP 转 PNG）；
- 可选：KLayout（仅用于 GDSII 独立复核，不装也能跑完所有任务）。

## 快速开始

```bash
# 构建 + 单元测试（4 个测试目标：task4/5/6/7_tests）
# 必须用 Release；Debug 版能跑但慢 3–5 倍
cmake -S code -B code/build -DCMAKE_BUILD_TYPE=Release
cmake --build code/build -j4
(cd code/build && ctest --output-on-failure)

# 检查构建类型（应为 Release）
grep CMAKE_BUILD_TYPE code/build/CMakeCache.txt

# 课堂测试1 逐字符回归（使用 adaptec1）
bash code/tests/classroom/verify.sh

# 任务4：三算法批量实验与图表
python3 code/experiments/scripts/run_experiments.py
python3 code/experiments/scripts/plot_results.py

# 任务5：三数据集 ePlace 实验
bash code/experiments/scripts/run_task5.sh

# 任务6：批量出图（默认 BMP→PNG；可选导出 GDSII）
bash code/experiments/scripts/run_task6.sh
# TASK6_GDS=1 bash code/experiments/scripts/run_task6.sh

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
    --plot ../../experiments/figures/task7/bmp/adaptec1_legal.bmp \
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
| 任务7 | Abacus 合法化（行/site 对齐、零重叠、避障） | ✅ 几何验收；HPWL 存在数据层冲突（见下） |

任务 1–7 均已完成三数据集实验；构建、单元测试、课堂测试1 回归、独立复核均通过。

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
  `code/experiments/results/placements/`、`code/experiments/results/task6_meta/`、
  `code/experiments/results/task7_meta/`、`code/experiments/logs/`、
  `code/experiments/figures/task*/bmp/`、`code/experiments/figures/task6/gds/`
  由 `.gitignore` 忽略，可随时重建；
- `third_party/CImg/` 只保留 `CImg.h`、许可证与 README，不携带
  examples/html/plugins（项目只写 BMP，不链接额外格式库）。

## 相关入口

- 项目总结报告：[docs/项目总结/项目总结报告.md](docs/项目总结/项目总结报告.md)
- 代码工程说明：[code/README.md](code/README.md)
- 实验脚本索引：[code/experiments/README.md](code/experiments/README.md)
- 文档索引：[docs/README.md](docs/README.md)
