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
#include "transform.h"

#include <cstdio>
#include <cmath>
#include <string>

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
} // namespace

int main()
{
    printf("============== 任务6 单元测试 ==============\n");
    testCimgSmoke();
    testPlotBounds();
    testTransform();

    printf("\n==============\n");
    printf("通过 %d，失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
