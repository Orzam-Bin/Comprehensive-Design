#ifndef PLOT_TRANSFORM_H
#define PLOT_TRANSFORM_H

#include "placedata.h"

// ===========================================================================
// 任务6：绘图范围与坐标变换
//
// 两套坐标系：
//   数学坐标系：原点左下，Y 向上，BookShelf / PlaceData 使用
//   屏幕坐标系：原点左上，Y 向下，CImg 使用
//
// 变换只依赖一个均匀 scale（不用 unitX/unitY），保证图形不被拉伸。
// 这里不碰 PlaceData 的解析层，也不修改任何坐标。
// ===========================================================================

namespace PLOT
{

struct Rect
{
    double llx, lly, urx, ury;

    Rect() : llx(0.0), lly(0.0), urx(0.0), ury(0.0) {}
    Rect(double x0, double y0, double x1, double y1)
        : llx(x0), lly(y0), urx(x1), ury(y1) {}

    double width()  const { return urx - llx; }
    double height() const { return ury - lly; }
    bool   valid()  const { return urx > llx && ury > lly; }
};

/** 闭区间像素矩形：CImg 的 draw_rectangle / 直接写像素都按闭区间理解 */
struct PixelRect
{
    int x1, y1, x2, y2;

    PixelRect() : x1(0), y1(0), x2(-1), y2(-1) {}
    PixelRect(int a, int b, int c, int d) : x1(a), y1(b), x2(c), y2(d) {}

    bool empty() const { return x2 < x1 || y2 < y1; }
};

struct Transform
{
    Rect   bounds;         // 数学坐标下的绘图范围
    int    imageW;         // 画布宽（像素）
    int    imageH;         // 画布高（像素）
    double marginX;        // 左右边距（像素）
    double marginY;        // 上下边距（像素）
    double scale;          // 像素 / 设计单位，两个方向相同

    Transform()
        : imageW(1), imageH(1), marginX(0.0), marginY(0.0), scale(1.0) {}

    /** 数学 x -> 屏幕 x */
    double sx(double x) const;
    /** 数学 y -> 屏幕 y（Y 轴翻转） */
    double sy(double y) const;
    /** 屏幕 x -> 数学 x */
    double toMathX(double px) const;
    /** 屏幕 y -> 数学 y */
    double toMathY(double py) const;
};

/**
 * 核心区域（PlaceData::chipRegion）。
 * 名字叫 chipRegion，但解析器实际存的是 .scl 的核心区域。
 * 非法时回退到 (0,0)-(1000,1000)，保证后续不除零。
 */
Rect coreBounds(const PlaceData &db);

/**
 * 绘图范围 = 核心区域 ∪ 所有可移动单元 ∪ 所有终端。
 * 必须包含终端：adaptec1 的 IO pad 在 core 外，thin1 的终端在 core 下方。
 * 也包含节点：原始 .pl 的节点可能堆在原点，让它们仍然可见而不是被裁掉。
 */
Rect computePlotBounds(const PlaceData &db);

/**
 * 由绘图范围和目标画布宽度生成变换。
 *
 * scale = (imageWidth - 2*margin) / bounds.width()
 * imageH 由宽高比推出；两个方向用同一个 scale。
 * 任一边超过 8000 px 时按受限方向缩小 scale，并回推另一边。
 */
Transform makeTransform(const Rect &bounds, int imageWidth, double margin);

/**
 * 数学矩形 -> 闭区间像素矩形。
 * Y 轴翻转后自动交换上下端点；宽/高至少 minW/minH 像素。
 */
PixelRect mathRectToPixels(const Transform &tf, const Rect &r,
                           int minW = 1, int minH = 1);

} // namespace PLOT

#endif
