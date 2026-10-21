#ifndef PLOT_GDSII_H
#define PLOT_GDSII_H

#include "placedata.h"

#include <string>

// ===========================================================================
// 任务6 可选：布局结果 -> GDSII
//
// 不依赖 gdspy/gdstk，按 GDSII 流格式手写记录：
//   HEADER / BGNLIB / LIBNAME / UNITS / BGNSTR / STRNAME
//   BOUNDARY(Layer, Datatype, XY) ... / ENDSTR / ENDLIB
//
// 层号约定：
//   1 标准单元，2 宏单元，3 固定终端，10 核心区域边框
//
// 坐标：1 DB unit = 1 设计单位（四舍五入到整数）。
// UNITS = (0.001, 1e-9)，即 1 DB unit = 1 nm（按设计文档约定）。
// ===========================================================================

namespace PLOT
{

struct GdsResult
{
    GdsResult() : boundaries(0), bytes(0), seconds(0.0) {}

    int       boundaries;   // 写入的 BOUNDARY 数（含核心边框）
    long long bytes;        // 文件字节数
    double    seconds;
};

/**
 * 把当前布局写成 GDSII。
 *
 * @param db     布局数据；只读
 * @param path   输出 .gds / .gdsii
 * @param result 可为空；回填边界数、字节数与耗时
 * @return 0 成功，-1 打不开文件，-2 路径非法
 */
int writeGds(const PlaceData &db, const std::string &path, GdsResult *result);

} // namespace PLOT

#endif
