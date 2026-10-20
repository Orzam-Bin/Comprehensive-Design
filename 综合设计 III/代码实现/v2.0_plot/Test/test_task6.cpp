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
} // namespace

int main()
{
    printf("============== 任务6 单元测试 ==============\n");
    testCimgSmoke();

    printf("\n==============\n");
    printf("通过 %d，失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
