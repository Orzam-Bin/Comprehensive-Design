#include "render.h"

#include "CImg.h"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace cimg_library;

namespace PLOT
{

// ---------------------------------------------------------------------------
// 颜色规范（与 任务6-设计文档.md §5.2 一致）
// ---------------------------------------------------------------------------
const unsigned char COLOR_BACKGROUND[3]    = {255, 255, 255};
const unsigned char COLOR_CORE[3]          = {242, 245, 249};
const unsigned char COLOR_ROW[3]           = {232, 236, 241};
const unsigned char COLOR_STANDARD[3]      = { 47, 109, 181};
const unsigned char COLOR_MACRO[3]         = { 46, 139,  87};
const unsigned char COLOR_TERMINAL[3]      = {192,  57,  43};
const unsigned char COLOR_FILLER[3]        = {154, 165, 177};
const unsigned char COLOR_NET[3]           = {107, 114, 128};
const unsigned char COLOR_CORE_BORDER[3]   = { 31,  58,  95};
const unsigned char COLOR_BOUNDS_BORDER[3] = { 17,  24,  39};
const unsigned char COLOR_TEXT[3]          = { 17,  24,  39};

namespace
{

/** 直接写像素；比逐矩形调用 draw_rectangle 快，50 万单元时差别明显 */
inline void fillRect(CImg<unsigned char> &img, const PixelRect &pr,
                     const unsigned char color[3])
{
    if (pr.empty()) return;

    const int w = (int)img.width();
    const int h = (int)img.height();
    const int x1 = std::max(0, pr.x1);
    const int y1 = std::max(0, pr.y1);
    const int x2 = std::min(w - 1, pr.x2);
    const int y2 = std::min(h - 1, pr.y2);
    if (x2 < x1 || y2 < y1) return;

    // CImg 的内存布局是平面式：x + y*W + z*W*H + c*W*H*D。
    // 不是 RGBRGB 交错，写错会把颜色拆到相邻像素/通道里。
    const size_t plane = (size_t)w * (size_t)h;
    unsigned char *data = img.data();
    for (int c = 0; c < 3; ++c)
    {
        unsigned char *base = data + (size_t)c * plane;
        for (int y = y1; y <= y2; ++y)
        {
            const size_t row = (size_t)y * (size_t)w;
            for (int x = x1; x <= x2; ++x)
                base[row + (size_t)x] = color[c];
        }
    }
}

/** 画矩形边框：用四条实心带拼，避免 CImg draw_rectangle 的取整差异 */
void drawOutline(CImg<unsigned char> &img, const PixelRect &pr,
                 int thickness, const unsigned char color[3])
{
    if (pr.empty() || thickness <= 0) return;

    const int t = thickness;
    fillRect(img, PixelRect(pr.x1, pr.y1, pr.x2, pr.y1 + t - 1), color);
    fillRect(img, PixelRect(pr.x1, pr.y2 - t + 1, pr.x2, pr.y2), color);
    fillRect(img, PixelRect(pr.x1, pr.y1, pr.x1 + t - 1, pr.y2), color);
    fillRect(img, PixelRect(pr.x2 - t + 1, pr.y1, pr.x2, pr.y2), color);
}

void drawCore(CImg<unsigned char> &img, const Transform &tf,
              const PlaceData &db)
{
    const Rect core(db.chipRegion.ll.x, db.chipRegion.ll.y,
                    db.chipRegion.ur.x, db.chipRegion.ur.y);
    if (!core.valid()) return;

    fillRect(img, mathRectToPixels(tf, core), COLOR_CORE);
}

void drawRows(CImg<unsigned char> &img, const Transform &tf,
              const PlaceData &db, RenderStats *stats)
{
    for (size_t i = 0; i < db.SiteRows.size(); ++i)
    {
        const SiteRow &row = db.SiteRows[i];

        const double y0 = row.bottom;
        const double y1 = (row.end.y > row.bottom) ? row.end.y
                                                   : row.bottom + row.height;
        if (row.end.x <= row.start.x || y1 <= y0)
            continue;

        fillRect(img, mathRectToPixels(
                          tf, Rect(row.start.x, y0, row.end.x, y1)),
                 COLOR_ROW);
        if (stats) stats->rowsDrawn++;
    }
}

/** 一个 Module 的数学矩形（coor 是左下角） */
Rect moduleRect(const Module *m)
{
    if (!m) return Rect();
    return Rect(m->coor.x, m->coor.y,
                m->coor.x + m->width, m->coor.y + m->height);
}

/**
 * 节点绘制顺序：标准单元 -> 宏单元 -> 终端。
 * 宏和终端后画，重叠时不会被大量标准单元盖住。
 */
void drawNodes(CImg<unsigned char> &img, const Transform &tf,
               const PlaceData &db, RenderStats *stats)
{
    // 1) 标准单元
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m || m->isMacro) continue;

        fillRect(img, mathRectToPixels(tf, moduleRect(m), 1, 1),
                 COLOR_STANDARD);
        if (stats) stats->nodesDrawn++;
    }

    // 2) 宏单元
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m || !m->isMacro) continue;

        fillRect(img, mathRectToPixels(tf, moduleRect(m), 1, 1),
                 COLOR_MACRO);
        if (stats) stats->macrosDrawn++;
    }

    // 3) 固定终端：至少 2 px，否则小 IO pad 在 1600 px 下几乎不可见
    for (size_t i = 0; i < db.Terminals.size(); ++i)
    {
        const Module *m = db.Terminals[i];
        if (!m) continue;

        fillRect(img, mathRectToPixels(tf, moduleRect(m), 2, 2),
                 COLOR_TERMINAL);
        if (stats) stats->terminalsDrawn++;
    }
}

void drawBorders(CImg<unsigned char> &img, const Transform &tf,
                 const PlaceData &db)
{
    const Rect core(db.chipRegion.ll.x, db.chipRegion.ll.y,
                    db.chipRegion.ur.x, db.chipRegion.ur.y);
    if (core.valid())
        drawOutline(img, mathRectToPixels(tf, core), 2, COLOR_CORE_BORDER);

    // 绘图范围边框（通常就是 margin 围出来的内框）
    drawOutline(img, mathRectToPixels(tf, tf.bounds), 1, COLOR_BOUNDS_BORDER);
}

} // namespace

int renderPlacement(const PlaceData &db, const Transform &tf,
                    const PlotOptions &opt, const std::string &path,
                    RenderStats *stats)
{
    if (tf.imageW <= 0 || tf.imageH <= 0 ||
        tf.imageW > 8000 || tf.imageH > 8000)
    {
        std::cerr << "[plot] 非法画布尺寸: " << tf.imageW << " x "
                  << tf.imageH << std::endl;
        return -4;
    }

    try
    {
        // 3 通道白色画布；depth=1
        CImg<unsigned char> img((unsigned)tf.imageW, (unsigned)tf.imageH,
                                1, 3, 255);

        drawCore(img, tf, db);
        if (opt.drawRows)
            drawRows(img, tf, db, stats);
        drawNodes(img, tf, db, stats);
        drawBorders(img, tf, db);

        // 网络/密度/注释在后续 commit 加入

        img.save_bmp(path.c_str());
    }
    catch (const CImgException &e)
    {
        std::cerr << "[plot] CImg 保存失败: " << path
                  << " (" << e.what() << ")" << std::endl;
        return -5;
    }
    catch (...)
    {
        std::cerr << "[plot] 未知错误，保存失败: " << path << std::endl;
        return -5;
    }

    return 0;
}

} // namespace PLOT
