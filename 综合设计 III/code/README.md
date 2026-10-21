# code：C++ 工程与实验工作区

## 构建

```bash
cmake -S . -B build
cmake --build build -j4
(cd build && ctest --output-on-failure)
```

依赖：

- C++11 编译器、CMake 3.5+；
- FFTW3（任务5 的 DCT）：Debian/Ubuntu 为 `sudo apt install libfftw3-dev`；
- CImg 已裁剪为 `third_party/CImg/CImg.h`，无需额外安装；
- X11/pthread 由任务6 的 CImg 链接需要。

## 目录

| 路径 | 内容 |
|---|---|
| `src/Common/` | `POS_2D`、`Module`、`SiteRow`、`Net`、`Pin` 等公共类型 |
| `src/PlaceData/` | BookShelf `.aux/.scl/.nodes/.nets/.pl` 解析 |
| `src/MyPlace/` | 任务4/5/7：HPWL、随机/聚类/二次方程、ePlace、Abacus |
| `src/Plot/` | 任务6：坐标变换、CImg 渲染、GDSII 导出 |
| `src/myplace_main.cpp` | CLI 入口与任务4–7 选项编排 |
| `tests/unit/` | task4/5/6/7 单元测试 |
| `tests/classroom/` | 课堂测试1 逐字符回归 |
| `data/BookShelf/` | thin1 / adaptec1 / adaptec4 |
| `experiments/` | 批量脚本、图集、结果、日志 |
| `third_party/CImg/` | `CImg.h` + 许可证 |
| `build/` | 本地构建（git 忽略） |

## 可执行目标

| 目标 | 用途 |
|---|---|
| `myplace` | 主程序：解析 + 任务4/5/6/7 |
| `myplace_tests` | 任务4 单元测试 |
| `task5_tests` | 任务5 单元测试 |
| `task6_tests` | 任务6 单元测试（CImg/BMP） |
| `task7_tests` | 任务7 单元测试（Abacus/合法化） |

## 常用命令

```bash
# 默认输出回归（课堂测试1）
bash tests/classroom/verify.sh

# 三数据集任务7 实验
bash experiments/scripts/run_task7.sh
bash experiments/scripts/run_task7.sh --check

# 单数据集
cd data/BookShelf
../../build/myplace adaptec1/adaptec1.aux --quad --save /tmp/adaptec1_quad.pl
```

所有算法入口都在显式选项后（`--random/--quad/--cluster/--eplace/--legalize`）；
不带选项时标准输出必须与课堂测试1 参考输出逐字节一致。

## 相关文档

- 顶层说明：[../README.md](../README.md)
- 实验脚本索引：[experiments/README.md](experiments/README.md)
- 任务文档：[../docs/README.md](../docs/README.md)
