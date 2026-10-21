# 综合设计 III：物理设计（布局）项目

本目录是《综合设计 III》的完整工程：BookShelf 解析、初始布局、ePlace 全局布局、
可视化、GDSII 导出与 Abacus 合法化。

## 目录结构

| 目录 | 内容 | 说明 |
|---|---|---|
| `测试集/BookShelf/` | thin1 / adaptec1 / adaptec4 | 课程提供的三套 benchmark |
| `项目指引/` | 任务2-4、任务5-7 推进指引 | 课程资料，只读 |
| `过程文档/` | 任务1–7 的开发步骤、设计、实验/实现报告、使用说明 | 交付文档 |
| `代码实现/v2.0_plot/` | C++ 工程（CMake） | 源码 + `Library/CImg/CImg.h` |
| `课堂测试/` | 默认输出回归脚本与期望输出 | `verify.sh` |
| `实验/` | 批量脚本、图集、结果 CSV、日志 | 见 `实验/README.md` |
| `.vscode/` | IntelliSense / CMake 配置 | 已指向 `代码实现/v2.0_plot` |

`代码实现/v2.0_plot/` 内部：

```text
Common/       公共类型（POS_2D、Module、SiteRow 等）
PlaceData/    BookShelf 解析
MyPlace/      任务4/5/7 的布局算法
Plot/         任务6 可视化与 GDSII
Test/         task4/5/6/7 单元测试
Library/CImg/ 只保留实际使用的 CImg.h 与许可证
build/        本地构建目录（git 忽略）
```

## 快速开始

```bash
# 构建 + 单元测试
cmake -S 代码实现/v2.0_plot -B 代码实现/v2.0_plot/build
cmake --build 代码实现/v2.0_plot/build -j4
(cd 代码实现/v2.0_plot/build && ctest --output-on-failure)

# 默认输出必须与课堂测试1 逐字符一致
bash 课堂测试/verify.sh

# 任务7：三数据集合法化 + 前后对比图 + 独立复核（约 2 分 15 秒）
bash 实验/run_task7.sh

# 只复核已有结果
bash 实验/run_task7.sh --check
```

单数据集示例：

```bash
cd 测试集/BookShelf
../../代码实现/v2.0_plot/build/myplace adaptec1/adaptec1.aux \
    --eplace --eplace-init quad --max-iter 200 \
    --legalize \
    --save ../../实验/results/placements/adaptec1_legal.pl \
    --plot ../../实验/figures/task7/adaptec1_legal.bmp \
    --plot-stage legal
```

## 任务状态

| 任务 | 内容 | 状态 |
|---|---|---|
| 任务1 | 远程开发 | ✅ |
| 任务2–4 | BookShelf 解析、HPWL、随机/聚类/二次方程布局 | ✅ |
| 任务5 | ePlace 全局布局（DCT、密度梯度、NAG） | ✅（HPWL/τ 口径见下） |
| 任务6 | CImg 可视化、GDSII/KLayout | ✅ |
| 任务7 | Abacus 合法化（行/site 对齐、零重叠、避障） | ✅ 几何验收；HPWL 口径待确认 |

### 已知验收口径冲突

- **任务5**：ePlace 相对二次方程初值的 HPWL 增加 35.5% / 69.0%，
  τ 未降到 0.1；原因是固定终端占掉核心区 43%–49%。详见
  [任务5-实验报告](过程文档/任务5-实验报告.md)。
- **任务7**：几何指标（零重叠、100% 行/site 对齐、边界内、固定终端未动）
  全部通过；但 HPWL 增加 +95.8% / +626.3% / +460.3%。
  三种独立对照表明当前 ePlace 输入下 ≤10% 不可达。详见
  [任务7-实验报告](过程文档/任务7-实验报告.md)。

## 生成物与版本控制

- 源码、文档、最终 PNG、CSV、`.pl` 合法化结果（本地）保留；
- `build/`、`Testing/`、`__pycache__/`、`实验/results/placements/`、
  `实验/logs/`、`实验/figures/task*/bmp/`、`实验/figures/task6/gds/`
  由 `.gitignore` 忽略，可随时重建；
- CImg 只保留 `CImg.h`，避免把 20+ MB 的 examples/html 带进仓库。

## 相关文档

- 任务5：[开发步骤](过程文档/任务5-开发步骤.md) ·
  [设计](过程文档/任务5-设计文档.md) · [实验报告](过程文档/任务5-实验报告.md)
- 任务6：[开发步骤](过程文档/任务6-开发步骤.md) ·
  [设计](过程文档/任务6-设计文档.md) · [使用说明](过程文档/任务6-使用说明.md) ·
  [实现报告](过程文档/任务6-实现报告.md)
- 任务7：[开发步骤](过程文档/任务7-开发步骤.md) ·
  [设计](过程文档/任务7-设计文档.md) · [使用说明](过程文档/任务7-使用说明.md) ·
  [实验报告](过程文档/任务7-实验报告.md) · [实现报告](过程文档/任务7-实现报告.md)
