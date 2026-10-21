#ifndef PLOT_H
#define PLOT_H

#include "transform.h"

#include <string>

// ===========================================================================
// 任务6：布局结果可视化
//
// 对外只暴露一个入口 plotPlacement()：
//   输入 PlaceData（已经装载好坐标）+ 输出路径 + 选项
//   输出 BMP 图像
//
// 本层不改任何布局坐标；CImg 只出现在 Plot/render.cpp，避免 main 和测试
// 被 2.9 MB 的头文件拖慢编译。
// ===========================================================================

namespace PLOT
{

// 颜色统一放在这里，测试直接引用同一常量，避免“文档一套、代码一套”。
// CImg 的颜色参数是 RGB 三元组，不是 0xRRGGBB。
extern const unsigned char COLOR_BACKGROUND[3];
extern const unsigned char COLOR_CORE[3];
extern const unsigned char COLOR_ROW[3];
extern const unsigned char COLOR_STANDARD[3];
extern const unsigned char COLOR_MACRO[3];
extern const unsigned char COLOR_TERMINAL[3];
extern const unsigned char COLOR_FILLER[3];
extern const unsigned char COLOR_NET[3];
extern const unsigned char COLOR_CORE_BORDER[3];
extern const unsigned char COLOR_BOUNDS_BORDER[3];
extern const unsigned char COLOR_TEXT[3];

struct PlotOptions
{
    PlotOptions()
        : imageWidth(1600),
          margin(24.0),
          maxNets(0),
          drawRows(true),
          drawLegend(true),
          drawDensity(false),
          cropCoreOnly(false)
    {
    }

    int         imageWidth;     // 画布宽度（像素），高度按范围推出
    double      margin;         // 四周像素边距
    int         maxNets;        // 0 = 不画网络；N = 按引脚数取前 N 条
    bool        drawRows;       // 是否画 SiteRow
    bool        drawLegend;     // 是否画图例/比例尺
    bool        drawDensity;    // 是否叠加密度热力图
    bool        cropCoreOnly;   // true = 只画核心区；false = 核心 ∪ 节点 ∪ 终端
    std::string title;          // 为空时自动生成
    std::string dataset;        // 元数据/标题用
    std::string stage;          // pl / quad / cluster / eplace / custom
};

struct PlotResult
{
    PlotResult()
        : imageW(0), imageH(0), scale(0.0),
          nodesDrawn(0), macrosDrawn(0), terminalsDrawn(0),
          rowsDrawn(0), netsDrawn(0), seconds(0.0)
    {
    }

    int    imageW;
    int    imageH;
    double scale;
    Rect   bounds;
    Transform transform;
    int    nodesDrawn;       // 标准单元
    int    macrosDrawn;
    int    terminalsDrawn;
    int    rowsDrawn;
    int    netsDrawn;
    double seconds;
};

/**
 * 画一张布局图。
 *
 * @param db     布局数据；只读，不修改任何坐标
 * @param path   输出路径；任务6 只支持 .bmp（PNG 由批量脚本用 Pillow 转）
 * @param opt    绘图选项
 * @param result 可为空；非空时回填尺寸、scale、耗时与对象计数
 * @return 0 成功；负数失败（调用方打印 stderr）
 */
int plotPlacement(const PlaceData &db, const std::string &path,
                  const PlotOptions &opt, PlotResult *result);

/**
 * 输出绘图元数据，供 Python 独立复核：
 *   图像尺寸、绘图范围、核心区域、scale、边距、对象计数，
 *   以及一批采样点的数学坐标与像素坐标。
 *
 * 采样点只取节点/终端的左下角，前 100 + 后 100 + 等距抽样，
 * 避免 50 万行文本。
 *
 * @return 0 成功，-1 失败
 */
int writePlotMeta(const PlaceData &db, const PlotOptions &opt,
                  const PlotResult &result, const std::string &path);

/**
 * 递归创建 path 的父目录；没有父目录时返回 0。
 * @return 0 成功，-1 失败（errno 保留）
 */
int ensureParentDir(const std::string &path);

} // namespace PLOT

#endif
