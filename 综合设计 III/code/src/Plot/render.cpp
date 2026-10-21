#include "render.h"

#include "CImg.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <numeric>
#include <vector>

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
            unsigned char *row = base + (size_t)y * (size_t)w;
            // 一行在平面内是连续的，用 fill 比逐像素写更快
            std::fill(row + x1, row + x2 + 1, color[c]);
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

inline int clampInt(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// ---------------------------------------------------------------------------
// 密度热力图
// ---------------------------------------------------------------------------
} // namespace

void densityColor(double t, unsigned char out[3])
{
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;

    // 0 用浅蓝灰而不是纯蓝：避免空 Bin 与标准单元同色
    static const double low[3]  = {235.0, 241.0, 250.0};
    static const double mid[3]  = {250.0, 204.0,  21.0};
    static const double high[3] = {192.0,  57.0,  43.0};

    double u;
    const double *a;
    const double *b;
    if (t <= 0.5)
    {
        u = t * 2.0;
        a = low;
        b = mid;
    }
    else
    {
        u = (t - 0.5) * 2.0;
        a = mid;
        b = high;
    }

    for (int c = 0; c < 3; ++c)
        out[c] = (unsigned char)std::llround(a[c] + (b[c] - a[c]) * u);
}

namespace
{

void drawDensity(CImg<unsigned char> &img, const Transform &tf,
                 const PlaceData &db)
{
    const int nx = 128;
    const int ny = 128;

    // 密度只在核心区统计；终端不算进“单元密度”
    const Rect region = coreBounds(db);
    if (!region.valid()) return;

    const double bw = region.width() / nx;
    const double bh = region.height() / ny;
    if (bw <= 0.0 || bh <= 0.0) return;

    std::vector<double> area((size_t)nx * ny, 0.0);

    for (size_t k = 0; k < db.Nodes.size(); ++k)
    {
        const Module *m = db.Nodes[k];
        if (!m) continue;

        const Rect r = moduleRect(m);
        const double x0 = std::max(r.llx, region.llx);
        const double x1 = std::min(r.urx, region.urx);
        const double y0 = std::max(r.lly, region.lly);
        const double y1 = std::min(r.ury, region.ury);
        if (x1 <= x0 || y1 <= y0) continue;

        int i0 = (int)std::floor((x0 - region.llx) / bw);
        int i1 = (int)std::ceil((x1 - region.llx) / bw) - 1;
        int j0 = (int)std::floor((y0 - region.lly) / bh);
        int j1 = (int)std::ceil((y1 - region.lly) / bh) - 1;
        i0 = clampInt(i0, 0, nx - 1);
        i1 = clampInt(i1, 0, nx - 1);
        j0 = clampInt(j0, 0, ny - 1);
        j1 = clampInt(j1, 0, ny - 1);

        for (int j = j0; j <= j1; ++j)
        {
            const double ya = std::max(y0, region.lly + j * bh);
            const double yb = std::min(y1, region.lly + (j + 1) * bh);
            for (int i = i0; i <= i1; ++i)
            {
                const double xa = std::max(x0, region.llx + i * bw);
                const double xb = std::min(x1, region.llx + (i + 1) * bw);
                area[(size_t)j * nx + i] += (xb - xa) * (yb - ya);
            }
        }
    }

    const double binArea = bw * bh;
    for (int j = 0; j < ny; ++j)
    {
        for (int i = 0; i < nx; ++i)
        {
            const double t = area[(size_t)j * nx + i] / binArea;
            unsigned char color[3];
            densityColor(t, color);

            const Rect bin(region.llx + i * bw, region.lly + j * bh,
                           region.llx + (i + 1) * bw, region.lly + (j + 1) * bh);

            // 相邻 Bin 用同一条四舍五入边界，避免 floor/ceil 造成 1 px 重叠，
            // 否则后画的空 Bin 会覆盖前一个非空 Bin 的边缘。
            int px1 = (int)std::llround(tf.sx(bin.llx));
            int px2 = (int)std::llround(tf.sx(bin.urx)) - 1;
            int py1 = (int)std::llround(tf.sy(bin.ury));
            int py2 = (int)std::llround(tf.sy(bin.lly)) - 1;
            if (px2 < px1) px2 = px1;
            if (py2 < py1) py2 = py1;

            fillRect(img, PixelRect(px1, py1, px2, py2), color);
        }
    }
}

/**
 * 网络抽样：按引脚数从大到小取前 maxNets 条。
 * 默认 0（不画）；大设计全画会糊成黑块。
 * 只画相邻引脚之间的线段，线宽 1 px、低不透明度。
 */
void drawNets(CImg<unsigned char> &img, const Transform &tf,
              const PlaceData &db, const PlotOptions &opt, RenderStats *stats)
{
    if (opt.maxNets <= 0 || db.Nets.empty())
        return;

    size_t limit = (size_t)opt.maxNets;
    if (opt.maxNets == INT_MAX && limit > 5000)
    {
        std::cerr << "[plot] --plot-nets all 在网络数 > 5000 时退化为前 5000 条"
                  << std::endl;
        limit = 5000;
    }
    if (limit > db.Nets.size())
        limit = db.Nets.size();
    if (limit == 0)
        return;

    std::vector<size_t> order(db.Nets.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;

    // 只取前 limit 条，不必对 50 万条网络做全排序
    std::partial_sort(order.begin(), order.begin() + (ptrdiff_t)limit,
                      order.end(),
                      [&db](size_t a, size_t b) {
                          const size_t da = db.Nets[a]->netPins.size();
                          const size_t dbb = db.Nets[b]->netPins.size();
                          if (da != dbb) return da > dbb;
                          return a < b;
                      });

    const int w = (int)img.width();
    const int h = (int)img.height();

    for (size_t k = 0; k < limit; ++k)
    {
        const Net *net = db.Nets[order[k]];
        if (!net || net->netPins.size() < 2)
            continue;

        bool drew = false;
        for (size_t i = 1; i < net->netPins.size(); ++i)
        {
            const Pin *p0 = net->netPins[i - 1];
            const Pin *p1 = net->netPins[i];
            if (!p0 || !p1 || !p0->module || !p1->module)
                continue;

            const double ax = p0->module->center.x + p0->offset.x;
            const double ay = p0->module->center.y + p0->offset.y;
            const double bx = p1->module->center.x + p1->offset.x;
            const double by = p1->module->center.y + p1->offset.y;

            const int x0 = clampInt((int)std::llround(tf.sx(ax)), 0, w - 1);
            const int y0 = clampInt((int)std::llround(tf.sy(ay)), 0, h - 1);
            const int x1 = clampInt((int)std::llround(tf.sx(bx)), 0, w - 1);
            const int y1 = clampInt((int)std::llround(tf.sy(by)), 0, h - 1);

            img.draw_line(x0, y0, x1, y1, COLOR_NET, 0.30f);
            drew = true;
        }
        if (drew && stats) stats->netsDrawn++;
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

/**
 * 标题（左上）、图例（右下）、比例尺（左下）。
 * CImg 内置字体只支持 ASCII，所以这里全部用英文。
 */
void drawAnnotations(CImg<unsigned char> &img, const Transform &tf,
                     const PlotOptions &opt)
{
    const int w = (int)img.width();
    const int h = (int)img.height();
    const int mx = (int)tf.marginX;
    const int my = (int)tf.marginY;

    // ---- 标题 ----
    std::string title = opt.title;
    if (title.empty())
    {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "  %dx%d  scale=%.4f",
                      tf.imageW, tf.imageH, tf.scale);
        title = opt.dataset.empty() ? "layout" : opt.dataset;
        if (!opt.stage.empty()) title += " " + opt.stage;
        title += buf;
    }
    if (h > 24)
        img.draw_text(mx, 4, title.c_str(), COLOR_TEXT, NULL, 1, 16);

    if (!opt.drawLegend || w < 420 || h < 120)
        return;

    // ---- 图例：三个色块 + 英文标签 ----
    const int sw = 12;
    const int itemSpan = 100;
    const int lx = w - mx - 3 * itemSpan;
    const int ly = h - my - 18;
    if (lx > mx)
    {
        const unsigned char *colors[3] = {
            COLOR_STANDARD, COLOR_MACRO, COLOR_TERMINAL};
        const char *labels[3] = {"std cell", "macro", "terminal"};

        for (int i = 0; i < 3; ++i)
        {
            const int x = lx + i * itemSpan;
            fillRect(img, PixelRect(x, ly, x + sw - 1, ly + sw - 1),
                     colors[i]);
            img.draw_text(x + sw + 3, ly - 2, labels[i],
                          COLOR_TEXT, NULL, 1, 12);
        }
    }

    // ---- 比例尺：选 1/2/5 × 10^k 中接近 120 px 的长度 ----
    double targetUnits = 120.0 / tf.scale;
    if (targetUnits > 0.0)
    {
        const double p = std::pow(10.0, std::floor(std::log10(targetUnits)));
        const double n = targetUnits / p;
        double nice = 1.0;
        if (n >= 7.5)      nice = 10.0;
        else if (n >= 3.5) nice = 5.0;
        else if (n >= 1.5) nice = 2.0;
        const double units = nice * p;
        int len = (int)std::llround(units * tf.scale);
        if (len < 8) len = 8;
        if (len > w - 2 * mx) len = std::max(8, w - 2 * mx);

        const int yy = h - my - 8;
        const int xx = mx;
        fillRect(img, PixelRect(xx, yy, xx + len, yy + 1), COLOR_TEXT);
        fillRect(img, PixelRect(xx, yy - 4, xx, yy + 5), COLOR_TEXT);
        fillRect(img, PixelRect(xx + len, yy - 4, xx + len, yy + 5),
                 COLOR_TEXT);

        char label[64];
        std::snprintf(label, sizeof(label), "%.0f units", units);
        img.draw_text(xx, yy - 20, label, COLOR_TEXT, NULL, 1, 12);
    }

    // ---- 密度色标：底部中央 0->1 ----
    if (opt.drawDensity && w >= 520)
    {
        const int barW = 120;
        const int barH = 10;
        const int bx = w / 2 - barW / 2;
        const int by = h - my - 12;

        for (int i = 0; i < barW; ++i)
        {
            unsigned char color[3];
            densityColor((double)i / (barW - 1), color);
            fillRect(img, PixelRect(bx + i, by, bx + i, by + barH - 1),
                     color);
        }
        img.draw_text(bx, by - 16, "density 0", COLOR_TEXT, NULL, 1, 12);
        img.draw_text(bx + barW - 8, by - 16, "1", COLOR_TEXT, NULL, 1, 12);
    }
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
        if (opt.drawDensity)
            drawDensity(img, tf, db);
        drawNets(img, tf, db, opt, stats);
        drawNodes(img, tf, db, stats);
        drawBorders(img, tf, db);
        drawAnnotations(img, tf, opt);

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
