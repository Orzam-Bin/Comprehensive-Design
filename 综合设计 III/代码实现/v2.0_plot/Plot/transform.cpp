#include "transform.h"

#include <algorithm>
#include <cmath>

namespace PLOT
{

// ---------------------------------------------------------------------------
// 坐标变换
// ---------------------------------------------------------------------------
double Transform::sx(double x) const
{
    return marginX + (x - bounds.llx) * scale;
}

double Transform::sy(double y) const
{
    // Y 轴翻转：数学上方的点，屏幕 y 更小
    return marginY + (bounds.ury - y) * scale;
}

double Transform::toMathX(double px) const
{
    return bounds.llx + (px - marginX) / scale;
}

double Transform::toMathY(double py) const
{
    return bounds.ury - (py - marginY) / scale;
}

// ---------------------------------------------------------------------------
// 绘图范围
// ---------------------------------------------------------------------------
Rect coreBounds(const PlaceData &db)
{
    Rect r(db.chipRegion.ll.x, db.chipRegion.ll.y,
           db.chipRegion.ur.x, db.chipRegion.ur.y);

    if (!r.valid())
    {
        // 空设计 / 解析失败时也要能出一张图，而不是除零
        r = Rect(0.0, 0.0, 1000.0, 1000.0);
    }
    return r;
}

namespace
{
void expandByModule(Rect &r, const Module *m)
{
    if (!m) return;

    const double x0 = m->coor.x;
    const double y0 = m->coor.y;
    const double x1 = x0 + m->width;
    const double y1 = y0 + m->height;

    r.llx = std::min(r.llx, std::min(x0, x1));
    r.lly = std::min(r.lly, std::min(y0, y1));
    r.urx = std::max(r.urx, std::max(x0, x1));
    r.ury = std::max(r.ury, std::max(y0, y1));
}
} // namespace

Rect computePlotBounds(const PlaceData &db)
{
    Rect r = coreBounds(db);

    for (size_t i = 0; i < db.Nodes.size(); ++i)
        expandByModule(r, db.Nodes[i]);
    for (size_t i = 0; i < db.Terminals.size(); ++i)
        expandByModule(r, db.Terminals[i]);

    // 极端情况下节点全是零尺寸、核心也非法，expand 后仍可能非法
    if (!r.valid())
        r = Rect(0.0, 0.0, 1000.0, 1000.0);
    return r;
}

// ---------------------------------------------------------------------------
// 变换构造
// ---------------------------------------------------------------------------
Transform makeTransform(const Rect &bounds, int imageWidth, double margin)
{
    Transform tf;
    tf.bounds = bounds.valid() ? bounds : Rect(0.0, 0.0, 1000.0, 1000.0);

    // 太小或负的边距没有意义，先夹到合理范围
    if (imageWidth < 32) imageWidth = 32;
    if (margin < 0.0) margin = 0.0;

    double innerW = (double)imageWidth - 2.0 * margin;
    if (innerW < 8.0)
    {
        // 边距吃掉整幅画布时，按画布宽度的 1/4 重新分配
        margin = (double)imageWidth / 4.0;
        innerW = (double)imageWidth - 2.0 * margin;
    }

    const double maxDim = 8000.0;
    double s = innerW / tf.bounds.width();
    double imageH = tf.bounds.height() * s + 2.0 * margin;

    // 高度超限：按高度重新定 scale，再回推宽度
    if (imageH > maxDim)
    {
        double availableH = maxDim - 2.0 * margin;
        if (availableH < 8.0)
        {
            margin = maxDim / 4.0;
            availableH = maxDim - 2.0 * margin;
        }
        s = availableH / tf.bounds.height();
        imageH = maxDim;
        imageWidth = (int)std::llround(tf.bounds.width() * s + 2.0 * margin);
    }

    // 宽度超限：按宽度重新定 scale，再回推高度
    if (imageWidth > (int)maxDim)
    {
        double availableW = maxDim - 2.0 * margin;
        if (availableW < 8.0)
        {
            margin = maxDim / 4.0;
            availableW = maxDim - 2.0 * margin;
        }
        s = availableW / tf.bounds.width();
        imageWidth = (int)maxDim;
        imageH = tf.bounds.height() * s + 2.0 * margin;
    }

    tf.imageW = std::max(1, imageWidth);
    tf.imageH = std::max(1, (int)std::llround(imageH));
    tf.marginX = margin;
    tf.marginY = margin;
    tf.scale = s;
    return tf;
}

// ---------------------------------------------------------------------------
// 矩形像素化
// ---------------------------------------------------------------------------
PixelRect mathRectToPixels(const Transform &tf, const Rect &r,
                           int minW, int minH)
{
    const double xa = tf.sx(r.llx);
    const double xb = tf.sx(r.urx);
    const double ya = tf.sy(r.lly);
    const double yb = tf.sy(r.ury);

    // 闭区间：floor 起点，ceil-1 终点；零宽度/零高度至少保留 1 px
    int x1 = (int)std::floor(std::min(xa, xb));
    int x2 = (int)std::ceil(std::max(xa, xb)) - 1;
    int y1 = (int)std::floor(std::min(ya, yb));
    int y2 = (int)std::ceil(std::max(ya, yb)) - 1;

    if (x2 < x1) x2 = x1;
    if (y2 < y1) y2 = y1;

    if (minW < 1) minW = 1;
    if (minH < 1) minH = 1;
    if (x2 < x1 + minW - 1) x2 = x1 + minW - 1;
    if (y2 < y1 + minH - 1) y2 = y1 + minH - 1;

    return PixelRect(x1, y1, x2, y2);
}

} // namespace PLOT
