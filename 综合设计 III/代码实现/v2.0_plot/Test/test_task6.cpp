// ===========================================================================
// 任务6 单元测试
//
// 本文件随任务6 的开发逐步扩展：
//   #2 CImg / BMP 冒烟
//   #3 绘图范围与坐标变换
//   #4 画布与静态图层
//   #5 节点、终端与宏单元
//   #6 网络与注释
//   #7 密度热力图
//
// 约定同任务4/5：每个用例打印 PASS/FAIL，最后汇总；有失败时返回 1，
// `ctest --output-on-failure` 能直接拦住回归。
// ===========================================================================

#include "CImg.h"
#include "gdsii.h"
#include "plot.h"
#include "render.h"
#include "transform.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace cimg_library;

namespace
{
int g_pass = 0;
int g_fail = 0;

void check(bool ok, const char *name)
{
    if (ok)
    {
        ++g_pass;
        printf("  [PASS] %s\n", name);
    }
    else
    {
        ++g_fail;
        printf("  [FAIL] %s\n", name);
    }
}

void checkNear(double got, double want, double tol, const char *name)
{
    const bool ok = std::fabs(got - want) <= tol;
    if (!ok)
        printf("         got=%.12g want=%.12g tol=%.12g\n", got, want, tol);
    check(ok, name);
}

void checkRectNear(const PLOT::Rect &got, const PLOT::Rect &want, const char *name)
{
    const bool ok = std::fabs(got.llx - want.llx) <= 1e-9 &&
                    std::fabs(got.lly - want.lly) <= 1e-9 &&
                    std::fabs(got.urx - want.urx) <= 1e-9 &&
                    std::fabs(got.ury - want.ury) <= 1e-9;
    if (!ok)
        printf("         got=(%.3f,%.3f)-(%.3f,%.3f) want=(%.3f,%.3f)-(%.3f,%.3f)\n",
               got.llx, got.lly, got.urx, got.ury,
               want.llx, want.lly, want.urx, want.ury);
    check(ok, name);
}

void checkPixel(const CImg<unsigned char> &img, int x, int y,
                const unsigned char want[3], const char *name)
{
    if (x < 0 || y < 0 || x >= (int)img.width() || y >= (int)img.height())
    {
        printf("         pixel (%d,%d) 越界\n", x, y);
        check(false, name);
        return;
    }
    const int r = img(x, y, 0), g = img(x, y, 1), b = img(x, y, 2);
    const bool ok = r == want[0] && g == want[1] && b == want[2];
    if (!ok)
        printf("         pixel (%d,%d) got=(%d,%d,%d) want=(%d,%d,%d)\n",
               x, y, r, g, b, want[0], want[1], want[2]);
    check(ok, name);
}

void checkPixelNot(const CImg<unsigned char> &img, int x, int y,
                   const unsigned char other[3], const char *name)
{
    if (x < 0 || y < 0 || x >= (int)img.width() || y >= (int)img.height())
    {
        check(false, name);
        return;
    }
    const bool same = img(x, y, 0) == other[0] &&
                      img(x, y, 1) == other[1] &&
                      img(x, y, 2) == other[2];
    check(!same, name);
}

std::string readTextFile(const std::string &path)
{
    std::ifstream in(path.c_str());
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::vector<unsigned char> readBytes(const std::string &path)
{
    std::ifstream in(path.c_str(), std::ios::binary);
    return std::vector<unsigned char>(
        (std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>());
}

uint16_t be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

int16_t beI16(const unsigned char *p)
{
    return (int16_t)be16(p);
}

int32_t beI32(const unsigned char *p)
{
    return (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                     ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

double gdsReal(const unsigned char *p)
{
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v = (v << 8) | p[i];

    const bool neg = (v >> 63) != 0;
    const int exp = (int)((v >> 56) & 0x7F);
    const uint64_t mant = v & 0x00FFFFFFFFFFFFFFULL;
    double value = (double)mant / 72057594037927936.0 *
                   std::pow(16.0, (double)(exp - 64));
    return neg ? -value : value;
}

bool nextRecord(const std::vector<unsigned char> &buf, size_t &pos,
                int &type, int &dataType,
                size_t &dataPos, size_t &dataLen)
{
    if (pos + 4 > buf.size()) return false;
    const int len = (int)be16(&buf[pos]);
    if (len < 4 || pos + (size_t)len > buf.size()) return false;

    type = buf[pos + 2];
    dataType = buf[pos + 3];
    dataPos = pos + 4;
    dataLen = (size_t)len - 4;
    pos += (size_t)len;
    return true;
}

bool regionHasColor(const CImg<unsigned char> &img,
                    int x0, int y0, int x1, int y1,
                    const unsigned char want[3])
{
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min((int)img.width() - 1, x1);
    y1 = std::min((int)img.height() - 1, y1);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (img(x, y, 0) == want[0] &&
                img(x, y, 1) == want[1] &&
                img(x, y, 2) == want[2])
                return true;
    return false;
}

// ---------------------------------------------------------------------------
// #2 CImg / BMP 冒烟：确认 CImg 能创建、写 BMP、读回。
// 这一层不依赖任何布局代码，先把图像库本身钉死。
// ---------------------------------------------------------------------------
void testCimgSmoke()
{
    printf("\n== CImg / BMP 冒烟 ==\n");

    const std::string path = "/tmp/myplace_task6_smoke.bmp";
    std::remove(path.c_str());

    CImg<unsigned char> img(4, 4, 1, 3, 0);
    img(1, 2, 0) = 11;
    img(1, 2, 1) = 22;
    img(1, 2, 2) = 33;

    bool saved = true;
    try
    {
        img.save_bmp(path.c_str());
    }
    catch (...)
    {
        saved = false;
    }
    check(saved, "CImg 能保存 BMP");

    CImg<unsigned char> back;
    bool loaded = true;
    try
    {
        back.load_bmp(path.c_str());
    }
    catch (...)
    {
        loaded = false;
    }
    check(loaded, "CImg 能读回 BMP");
    check(back.width() == 4 && back.height() == 4 && back.spectrum() == 3,
          "读回的 BMP 尺寸与通道数正确");
    check(back(1, 2, 0) == 11 && back(1, 2, 1) == 22 && back(1, 2, 2) == 33,
          "读回的 BMP 像素值一致");

    std::remove(path.c_str());
}

// ---------------------------------------------------------------------------
// #3 绘图范围：核心 ∪ 节点 ∪ 终端
// ---------------------------------------------------------------------------
void testPlotBounds()
{
    printf("\n== 绘图范围 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    checkRectNear(PLOT::computePlotBounds(db),
                  PLOT::Rect(0, 0, 100, 100), "无节点时范围 = 核心区域");

    Module outsideNode(0, "n0", 20.0f, 10.0f);
    outsideNode.coor = POS_2D(-10.0f, -5.0f);
    db.Nodes.push_back(&outsideNode);

    checkRectNear(PLOT::computePlotBounds(db),
                  PLOT::Rect(-10, -5, 100, 100), "节点在核心外时范围扩展");

    Module outsideTerminal(1, "t0", 10.0f, 20.0f);
    outsideTerminal.coor = POS_2D(105.0f, 90.0f);
    outsideTerminal.isFixed = true;
    db.Terminals.push_back(&outsideTerminal);

    checkRectNear(PLOT::computePlotBounds(db),
                  PLOT::Rect(-10, -5, 115, 110), "终端在核心外时范围扩展");

    PlaceData bad;
    bad.chipRegion.ll = POS_2D(0.0f, 0.0f);
    bad.chipRegion.ur = POS_2D(0.0f, 0.0f);
    checkRectNear(PLOT::computePlotBounds(bad),
                  PLOT::Rect(0, 0, 1000, 1000), "非法核心区域有兜底范围");
}

// ---------------------------------------------------------------------------
// #3 坐标变换
// ---------------------------------------------------------------------------
void testTransform()
{
    printf("\n== 坐标变换 ==\n");

    PLOT::Transform tf = PLOT::makeTransform(
        PLOT::Rect(0, 0, 100, 50), 224, 12.0);

    check(tf.imageW == 224 && tf.imageH == 124, "画布尺寸由宽高比推出");
    checkNear(tf.scale, 2.0, 1e-12, "均匀 scale = 2");

    checkNear(tf.sx(0), 12.0, 1e-12, "数学左边界 -> 屏幕 x = margin");
    checkNear(tf.sx(100), 212.0, 1e-12, "数学右边界 -> 屏幕 x = W - margin");
    checkNear(tf.sy(0), 112.0, 1e-12, "数学下边界 -> 屏幕下方（Y 翻转）");
    checkNear(tf.sy(50), 12.0, 1e-12, "数学上边界 -> 屏幕上方（Y 翻转）");
    check(tf.sy(0) > tf.sy(50), "数学上方的点屏幕 y 更小");

    checkNear(tf.toMathX(tf.sx(37.5)), 37.5, 1e-9, "x 正反变换往返");
    checkNear(tf.toMathY(tf.sy(12.5)), 12.5, 1e-9, "y 正反变换往返");

    PLOT::PixelRect full = PLOT::mathRectToPixels(
        tf, PLOT::Rect(0, 0, 100, 50));
    check(full.x1 == 12 && full.x2 == 211, "范围矩形 x 像素化正确");
    check(full.y1 == 12 && full.y2 == 111, "范围矩形 y 像素化正确");
    check(full.y1 <= full.y2, "Y 翻转后矩形上下端点已交换");

    PLOT::Transform tiny = PLOT::makeTransform(
        PLOT::Rect(0, 0, 10000, 10000), 100, 10.0);
    PLOT::PixelRect one = PLOT::mathRectToPixels(
        tiny, PLOT::Rect(0, 0, 1, 1));
    check(one.x2 >= one.x1 && one.y2 >= one.y1, "极小矩形至少占 1 px");

    PLOT::PixelRect term = PLOT::mathRectToPixels(
        tiny, PLOT::Rect(0, 0, 1, 1), 2, 2);
    check(term.x2 - term.x1 + 1 >= 2 && term.y2 - term.y1 + 1 >= 2,
          "终端最小 2 px");

    PLOT::Transform capped = PLOT::makeTransform(
        PLOT::Rect(0, 0, 100, 2000), 8000, 10.0);
    check(capped.imageH <= 8000 && capped.imageW <= 8000, "超大画布被夹到 8000 px");
    check(capped.scale < 8.0, "夹紧后 scale 随之缩小");
}

// ---------------------------------------------------------------------------
// #4 画布与静态图层：背景、核心底色、SiteRow、边框
// ---------------------------------------------------------------------------
void testCanvasStaticLayers()
{
    printf("\n== 画布与静态图层 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    SiteRow row;
    row.bottom = 0.0;
    row.height = 10.0;
    row.start = POS_2D(0.0f, 0.0f);
    row.end = POS_2D(100.0f, 10.0f);
    db.SiteRows.push_back(row);

    PLOT::PlotOptions opt;
    opt.imageWidth = 220;
    opt.margin = 10.0;
    opt.drawLegend = false;
    opt.title = "static";

    const std::string path = "/tmp/myplace_task6_static.bmp";
    std::remove(path.c_str());

    PLOT::PlotResult res;
    const int rc = PLOT::plotPlacement(db, path, opt, &res);
    check(rc == 0, "静态图层绘图返回 0");
    check(res.imageW == 220 && res.imageH == 220, "画布 220x220");
    check(res.rowsDrawn == 1, "绘制了 1 条 SiteRow");

    CImg<unsigned char> img;
    img.load_bmp(path.c_str());
    check((int)img.width() == 220 && (int)img.height() == 220,
          "读回的图像尺寸正确");
    checkPixel(img, 0, 0, PLOT::COLOR_BACKGROUND, "边距外是白色背景");
    checkPixel(img, 110, 50, PLOT::COLOR_CORE, "核心区底色正确");
    checkPixel(img, 110, 200, PLOT::COLOR_ROW, "SiteRow 行带正确");
    checkPixel(img, 10, 10, PLOT::COLOR_BOUNDS_BORDER, "绘图范围边框正确");
    checkPixel(img, 11, 150, PLOT::COLOR_CORE_BORDER, "核心区边框正确");

    // 只支持 BMP；请求 PNG 必须明确失败，而不是生成坏文件
    const std::string pngPath = "/tmp/myplace_task6_static.png";
    std::remove(pngPath.c_str());
    const int pngRc = PLOT::plotPlacement(db, pngPath, opt, NULL);
    check(pngRc < 0, "请求 .png 时明确返回失败");
    std::remove(pngPath.c_str());

    // 空设计：核心有效、没有节点/行，也要能出图
    PlaceData empty;
    empty.chipRegion.ll = POS_2D(0.0f, 0.0f);
    empty.chipRegion.ur = POS_2D(50.0f, 50.0f);
    PLOT::PlotOptions eopt;
    eopt.imageWidth = 120;
    eopt.margin = 10.0;
    eopt.drawLegend = false;
    eopt.title = "empty";
    const std::string emptyPath = "/tmp/myplace_task6_empty.bmp";
    std::remove(emptyPath.c_str());
    PLOT::PlotResult eres;
    check(PLOT::plotPlacement(empty, emptyPath, eopt, &eres) == 0,
          "空设计能出图");
    CImg<unsigned char> eimg;
    eimg.load_bmp(emptyPath.c_str());
    check((int)eimg.width() == 120 && (int)eimg.height() == 120,
          "空设计画布尺寸正确");

    // 绘图不得修改布局坐标
    Module m(0, "m0", 10.0f, 10.0f);
    m.coor = POS_2D(20.0f, 30.0f);
    m.center = POS_2D(25.0f, 35.0f);
    db.Nodes.push_back(&m);
    const float beforeX = m.coor.x, beforeY = m.coor.y;
    const float beforeCx = m.center.x, beforeCy = m.center.y;
    PLOT::plotPlacement(db, path, opt, &res);
    check(m.coor.x == beforeX && m.coor.y == beforeY &&
          m.center.x == beforeCx && m.center.y == beforeCy,
          "绘图前后坐标与 center 不变");
}

// ---------------------------------------------------------------------------
// #5 节点、终端与宏单元
// ---------------------------------------------------------------------------
void testNodesAndTypes()
{
    printf("\n== 节点、终端与宏单元 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    Module standard(0, "std", 20.0f, 20.0f);
    standard.coor = POS_2D(10.0f, 10.0f);
    db.Nodes.push_back(&standard);

    Module macro(1, "macro", 10.0f, 10.0f);
    macro.isMacro = true;
    macro.coor = POS_2D(50.0f, 50.0f);
    db.Nodes.push_back(&macro);

    Module terminal(2, "term", 5.0f, 5.0f);
    terminal.isFixed = true;
    terminal.coor = POS_2D(90.0f, 90.0f);
    db.Terminals.push_back(&terminal);

    // 与终端同位置的标准单元：终端后画，应该覆盖它
    Module overlapped(3, "over", 5.0f, 5.0f);
    overlapped.coor = POS_2D(90.0f, 90.0f);
    db.Nodes.push_back(&overlapped);

    PLOT::PlotOptions opt;
    opt.imageWidth = 220;
    opt.margin = 10.0;
    opt.drawRows = false;
    opt.drawLegend = false;
    opt.title = "types";

    const std::string path = "/tmp/myplace_task6_types.bmp";
    std::remove(path.c_str());

    PLOT::PlotResult res;
    const int rc = PLOT::plotPlacement(db, path, opt, &res);
    check(rc == 0, "节点绘图返回 0");
    check(res.nodesDrawn == 2, "标准单元计数 = 2");
    check(res.macrosDrawn == 1, "宏单元计数 = 1");
    check(res.terminalsDrawn == 1, "终端计数 = 1");

    CImg<unsigned char> img;
    img.load_bmp(path.c_str());

    // scale=2, margin=10, 画布 220x220
    checkPixel(img, 50, 170, PLOT::COLOR_STANDARD, "标准单元为蓝色");
    checkPixel(img, 120, 100, PLOT::COLOR_MACRO, "宏单元为绿色");
    checkPixel(img, 195, 25, PLOT::COLOR_TERMINAL, "终端为红色且覆盖同位置标准单元");
}

// ---------------------------------------------------------------------------
// #6 网络抽样与图例/比例尺/标题
// ---------------------------------------------------------------------------
void testNetsAndAnnotations()
{
    printf("\n== 网络与注释 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    Module a(0, "a", 10.0f, 10.0f);
    a.coor = POS_2D(10.0f, 10.0f);
    a.center = POS_2D(15.0f, 15.0f);
    Module b(1, "b", 10.0f, 10.0f);
    b.coor = POS_2D(80.0f, 80.0f);
    b.center = POS_2D(85.0f, 85.0f);
    db.Nodes.push_back(&a);
    db.Nodes.push_back(&b);

    Pin pa;
    pa.module = &a;
    Pin pb;
    pb.module = &b;
    Net net;
    net.netPins.push_back(&pa);
    net.netPins.push_back(&pb);
    a.nets.push_back(&net);
    b.nets.push_back(&net);
    db.Nets.push_back(&net);

    PLOT::PlotOptions opt;
    opt.imageWidth = 620;
    opt.margin = 10.0;
    opt.drawRows = false;
    opt.drawLegend = true;
    opt.maxNets = 1;
    opt.title = "net test";
    opt.dataset = "synthetic";
    opt.stage = "test";

    const std::string path = "/tmp/myplace_task6_nets.bmp";
    std::remove(path.c_str());

    PLOT::PlotResult res;
    check(PLOT::plotPlacement(db, path, opt, &res) == 0, "网络/注释绘图返回 0");
    check(res.netsDrawn == 1, "maxNets=1 时只画 1 条网络");

    CImg<unsigned char> img;
    img.load_bmp(path.c_str());
    checkPixelNot(img, 310, 310, PLOT::COLOR_CORE,
                  "网络线在中点可见（与核心底色不同）");
    check(regionHasColor(img, 10, 4, 400, 22, PLOT::COLOR_TEXT),
          "标题文字已绘制");
    checkPixel(img, 15, 602, PLOT::COLOR_TEXT, "比例尺横线位置正确");
    checkPixel(img, 310, 592, PLOT::COLOR_STANDARD, "图例色块位置正确");

    // maxNets=0 时不画网络
    PLOT::PlotOptions off = opt;
    off.imageWidth = 220;
    off.drawLegend = false;
    off.title = "no nets";
    off.maxNets = 0;
    const std::string path2 = "/tmp/myplace_task6_nonets.bmp";
    std::remove(path2.c_str());
    PLOT::PlotResult res2;
    check(PLOT::plotPlacement(db, path2, off, &res2) == 0, "不画网络时正常出图");
    check(res2.netsDrawn == 0, "maxNets=0 时网络计数为 0");

    // all 在只有 1 条网络时应画 1 条
    off.maxNets = 1000;
    const std::string path3 = "/tmp/myplace_task6_allnets.bmp";
    std::remove(path3.c_str());
    PLOT::PlotResult res3;
    check(PLOT::plotPlacement(db, path3, off, &res3) == 0, "多条网络时正常出图");
    check(res3.netsDrawn == 1, "maxNets 大于网络数时画全部网络");
}

// ---------------------------------------------------------------------------
// #7 密度热力图
// ---------------------------------------------------------------------------
void testDensity()
{
    printf("\n== 密度热力图 ==\n");

    unsigned char c0[3], c5[3], c10[3];
    PLOT::densityColor(0.0, c0);
    PLOT::densityColor(0.5, c5);
    PLOT::densityColor(1.0, c10);
    check(c0[0] == 235 && c0[1] == 241 && c0[2] == 250, "密度 0 为浅蓝灰");
    check(c5[0] == 250 && c5[1] == 204 && c5[2] == 21, "密度 0.5 为黄色");
    check(c10[0] == 192 && c10[1] == 57 && c10[2] == 43, "密度 1 为红色");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    PLOT::PlotOptions opt;
    opt.imageWidth = 220;
    opt.margin = 10.0;
    opt.drawRows = false;
    opt.drawLegend = false;
    opt.drawDensity = true;
    opt.title = "density";

    const std::string path = "/tmp/myplace_task6_density.bmp";
    std::remove(path.c_str());
    PLOT::PlotResult res;
    check(PLOT::plotPlacement(db, path, opt, &res) == 0, "空设计密度图出图");

    CImg<unsigned char> img;
    img.load_bmp(path.c_str());
    checkPixel(img, 110, 110, c0, "空核心区的密度为 0（浅蓝灰）");

    // 一个只占 0.5x0.5 的单元：它所在 Bin 的像素应偏离 0 色阶
    Module m(0, "m", 0.5f, 0.5f);
    m.coor = POS_2D(10.0f, 10.0f);
    db.Nodes.push_back(&m);
    const std::string path2 = "/tmp/myplace_task6_density2.bmp";
    std::remove(path2.c_str());
    check(PLOT::plotPlacement(db, path2, opt, &res) == 0, "有单元时密度图出图");

    CImg<unsigned char> img2;
    img2.load_bmp(path2.c_str());
    const int px = 31, py = 189;   // math ≈ (10.7, 10.7)，落在单元所在 Bin 内
    checkPixelNot(img2, px, py, c0, "有单元的 Bin 不再是 0 色阶");

    // 关闭密度时核心区恢复底色
    opt.drawDensity = false;
    const std::string path3 = "/tmp/myplace_task6_nodensity.bmp";
    std::remove(path3.c_str());
    check(PLOT::plotPlacement(db, path3, opt, &res) == 0, "关闭密度时正常出图");
    CImg<unsigned char> img3;
    img3.load_bmp(path3.c_str());
    checkPixel(img3, 110, 110, PLOT::COLOR_CORE, "关闭密度后核心区恢复底色");
}

// ---------------------------------------------------------------------------
// #9 高分辨率：2000 px 画布 + 1 万个单元
// ---------------------------------------------------------------------------
void testHighResolution()
{
    printf("\n== 高分辨率 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(1000.0f, 1000.0f);

    std::vector<Module> cells;
    cells.reserve(10000);
    for (int i = 0; i < 10000; ++i)
    {
        Module m(i, "c", 1.0f, 1.0f);
        m.coor = POS_2D((float)((i % 100) * 10), (float)((i / 100) * 10));
        m.center = POS_2D(m.coor.x + 0.5f, m.coor.y + 0.5f);
        cells.push_back(m);
    }
    for (size_t i = 0; i < cells.size(); ++i)
        db.Nodes.push_back(&cells[i]);

    PLOT::PlotOptions opt;
    opt.imageWidth = 2000;
    opt.margin = 10.0;
    opt.drawRows = false;
    opt.drawLegend = false;
    opt.title = "large";

    const std::string path = "/tmp/myplace_task6_large.bmp";
    std::remove(path.c_str());

    PLOT::PlotResult res;
    check(PLOT::plotPlacement(db, path, opt, &res) == 0, "高分辨率绘图返回 0");
    check(res.imageW == 2000 && res.imageH == 2000, "2000x2000 画布");
    check(res.nodesDrawn == 10000, "1 万个单元全部绘制");
    check(res.seconds < 5.0, "1 万单元绘图耗时 < 5 s");

    CImg<unsigned char> img;
    img.load_bmp(path.c_str());
    check((int)img.width() == 2000 && (int)img.height() == 2000,
          "高分辨率 BMP 尺寸正确");
}

// ---------------------------------------------------------------------------
// #10 绘图元数据
// ---------------------------------------------------------------------------
void testPlotMeta()
{
    printf("\n== 绘图元数据 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    Module n(0, "n", 10.0f, 10.0f);
    n.coor = POS_2D(10.0f, 20.0f);
    n.center = POS_2D(15.0f, 25.0f);
    db.Nodes.push_back(&n);

    Module t(1, "t", 10.0f, 10.0f);
    t.coor = POS_2D(90.0f, 80.0f);
    t.center = POS_2D(95.0f, 85.0f);
    t.isFixed = true;
    db.Terminals.push_back(&t);

    PLOT::PlotOptions opt;
    opt.imageWidth = 220;
    opt.margin = 10.0;
    opt.drawLegend = false;
    opt.title = "meta";
    opt.dataset = "synthetic";
    opt.stage = "test";

    const std::string imgPath = "/tmp/myplace_task6_meta.bmp";
    const std::string metaPath = "/tmp/myplace_task6_meta.txt";
    std::remove(imgPath.c_str());
    std::remove(metaPath.c_str());

    PLOT::PlotResult res;
    check(PLOT::plotPlacement(db, imgPath, opt, &res) == 0, "元数据用例绘图成功");
    check(PLOT::writePlotMeta(db, opt, res, metaPath) == 0, "元数据写入成功");

    const std::string text = readTextFile(metaPath);
    check(text.find("version 1") != std::string::npos, "meta 版本行");
    check(text.find("image 220 220") != std::string::npos, "meta 图像尺寸");
    check(text.find("bounds 0 0 100 100") != std::string::npos, "meta 绘图范围");
    check(text.find("scale 2") != std::string::npos, "meta scale");
    check(text.find("counts nodes 1 terminals 1 rows 0") != std::string::npos,
          "meta 对象计数");
    check(text.find("node 0 10 20 30 170 standard") != std::string::npos,
          "meta 节点采样坐标");
    check(text.find("terminal 0 90 80 190 50 terminal") != std::string::npos,
          "meta 终端采样坐标");
}

// ---------------------------------------------------------------------------
// #13 GDSII 导出
// ---------------------------------------------------------------------------
void testGdsii()
{
    printf("\n== GDSII 导出 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    Module standard(0, "std", 30.0f, 40.0f);
    standard.coor = POS_2D(10.0f, 20.0f);
    db.Nodes.push_back(&standard);

    Module macro(1, "macro", 10.0f, 10.0f);
    macro.isMacro = true;
    macro.coor = POS_2D(60.0f, 60.0f);
    db.Nodes.push_back(&macro);

    Module terminal(2, "term", 5.0f, 5.0f);
    terminal.isFixed = true;
    terminal.coor = POS_2D(90.0f, 90.0f);
    db.Terminals.push_back(&terminal);

    const std::string path = "/tmp/myplace_task6.gds";
    std::remove(path.c_str());

    PLOT::GdsResult res;
    check(PLOT::writeGds(db, path, &res) == 0, "GDSII 写入返回 0");
    check(res.boundaries == 4, "边界数 = 3 个对象 + 核心区");

    const std::vector<unsigned char> buf = readBytes(path);
    check((long long)buf.size() == res.bytes, "GdsResult.bytes 与文件大小一致");
    check(buf.size() > 4, "GDSII 文件非空");

    int version = -1;
    double unit0 = 0.0, unit1 = 0.0;
    int lastType = -1;
    std::vector<int> layers;
    std::vector<std::vector<std::pair<int, int> > > polys;

    bool inBoundary = false;
    int curLayer = -1;
    std::vector<std::pair<int, int> > curXY;

    size_t pos = 0;
    int type = 0, dataType = 0;
    size_t dataPos = 0, dataLen = 0;
    while (nextRecord(buf, pos, type, dataType, dataPos, dataLen))
    {
        if (type == 0x00 && dataLen >= 2)
        {
            version = beI16(&buf[dataPos]);
        }
        else if (type == 0x03 && dataLen >= 16)
        {
            unit0 = gdsReal(&buf[dataPos]);
            unit1 = gdsReal(&buf[dataPos + 8]);
        }
        else if (type == 0x08)
        {
            inBoundary = true;
            curLayer = -1;
            curXY.clear();
        }
        else if (type == 0x0D && dataLen >= 2)
        {
            curLayer = beI16(&buf[dataPos]);
        }
        else if (type == 0x10 && inBoundary)
        {
            const size_t n = dataLen / 8;
            for (size_t i = 0; i < n; ++i)
                curXY.push_back(std::make_pair(
                    beI32(&buf[dataPos + i * 8]),
                    beI32(&buf[dataPos + i * 8 + 4])));
        }
        else if (type == 0x11 && inBoundary)
        {
            layers.push_back(curLayer);
            polys.push_back(curXY);
            inBoundary = false;
        }
        lastType = type;
    }

    check(version == 600, "HEADER 版本 = 600");
    checkNear(unit0, 0.001, 1e-12, "UNITS 第一项 = 0.001");
    checkNear(unit1, 1e-9, 1e-20, "UNITS 第二项 = 1e-9");
    check(layers.size() == 4, "解析到 4 个 BOUNDARY");
    check(layers.size() == 4 && layers[0] == 1 && layers[1] == 2 &&
          layers[2] == 3 && layers[3] == 10,
          "层号依次为 1/2/3/10");
    check(polys.size() == 4 && polys[0].size() == 5, "多边形 5 个点（闭合）");
    check(polys.size() == 4 &&
          polys[0][0].first == 10 && polys[0][0].second == 20 &&
          polys[0][1].first == 40 && polys[0][2].second == 60 &&
          polys[0][3].first == 10 && polys[0][4] == polys[0][0],
          "标准单元矩形坐标与闭合点正确");
    check(polys.size() == 4 && polys[3][0].first == 0 &&
          polys[3][0].second == 0 && polys[3][2].first == 100 &&
          polys[3][2].second == 100, "核心区边框坐标正确");
    check(lastType == 0x04, "最后一条记录为 ENDLIB");

    // 空设计：只有核心区
    PlaceData empty;
    empty.chipRegion.ll = POS_2D(0.0f, 0.0f);
    empty.chipRegion.ur = POS_2D(50.0f, 50.0f);
    const std::string emptyPath = "/tmp/myplace_task6_empty.gds";
    std::remove(emptyPath.c_str());
    PLOT::GdsResult eres;
    check(PLOT::writeGds(empty, emptyPath, &eres) == 0, "空设计 GDSII 写入成功");
    check(eres.boundaries == 1, "空设计只有核心区边界");

    // 扩展名错误
    const std::string badPath = "/tmp/myplace_task6_bad.txt";
    std::remove(badPath.c_str());
    check(PLOT::writeGds(db, badPath, NULL) == -2, "非 .gds/.gdsii 扩展名被拒绝");

    // 浮点加法必须在 double 里做：float 16379.499 + 8 会先舍入成 16387.5，
    // 再 floor(+0.5) 就多进 1 个单位。这里钉住这个回归。
    PlaceData roundDb;
    roundDb.chipRegion.ll = POS_2D(16000.0f, 8000.0f);
    roundDb.chipRegion.ur = POS_2D(17000.0f, 9000.0f);
    Module roundCell(0, "round", 8.0f, 12.0f);
    roundCell.coor = POS_2D(16379.499f, 8875.68555f);
    roundDb.Nodes.push_back(&roundCell);

    const std::string roundPath = "/tmp/myplace_task6_round.gds";
    std::remove(roundPath.c_str());
    check(PLOT::writeGds(roundDb, roundPath, NULL) == 0, "浮点边界用例写入成功");

    const std::vector<unsigned char> rbuf = readBytes(roundPath);
    size_t rpos = 0;
    int rtype = 0, rdtype = 0;
    size_t rdp = 0, rdl = 0;
    bool foundXY = false;
    std::vector<std::pair<int, int> > rxy;
    while (nextRecord(rbuf, rpos, rtype, rdtype, rdp, rdl))
    {
        if (rtype == 0x10)
        {
            const size_t n = rdl / 8;
            for (size_t i = 0; i < n; ++i)
                rxy.push_back(std::make_pair(
                    beI32(&rbuf[rdp + i * 8]),
                    beI32(&rbuf[rdp + i * 8 + 4])));
            foundXY = true;
            break;
        }
    }
    check(foundXY && rxy.size() == 5 &&
          rxy[0].first == 16379 && rxy[1].first == 16387,
          "float 边界坐标按 double 相加后正确取整");
}
} // namespace

int main()
{
    printf("============== 任务6 单元测试 ==============\n");
    testCimgSmoke();
    testPlotBounds();
    testTransform();
    testCanvasStaticLayers();
    testNodesAndTypes();
    testNetsAndAnnotations();
    testDensity();
    testHighResolution();
    testPlotMeta();
    testGdsii();

    printf("\n==============\n");
    printf("通过 %d，失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
