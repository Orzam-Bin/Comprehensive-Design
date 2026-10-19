// ===========================================================================
// 任务5 单元测试骨架
//
// 当前只验证测试框架本身和公共数据结构。后续按开发路线补：
//   #4 Bin 网格 / 终端密度 / dark 密度
//   #5 Filler 初始化 / 密度溢出率 τ
//   #6 DCT 正逆变换
//   #7 密度场 / 电势 / 电场 / 密度梯度
//   #8 LSE 平滑线长与梯度
//   #9 NAG 更新 / λ / 停止判定
//
// 约定：每个测试打印 PASS/FAIL，最后汇总；有失败时进程返回 1，
// 这样 `ctest --output-on-failure` 能直接拦住回归。
// ===========================================================================

#include "../Common/common.h"
#include "../Common/objects.h"

#include <cmath>
#include <cstdio>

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

// ---------------------------------------------------------------------------
// 公共数据结构：这些是任务5 所有模块的底层约定，先钉死。
// ---------------------------------------------------------------------------
void testBasicTypes()
{
    printf("\n== 公共数据结构 ==\n");

    POS_2D p;                                  // 默认应为 (0,0)
    check(p.x == 0.0f && p.y == 0.0f, "POS_2D 默认值为 (0,0)");

    POS_2D q(3.0f, 4.0f);
    check(q.x == 3.0f && q.y == 4.0f, "POS_2D 构造函数");

    CRect r;
    r.ll = POS_2D(10.0f, 20.0f);
    r.ur = POS_2D(30.0f, 50.0f);
    checkNear(r.getWidth(), 20.0, 1e-6, "CRect 宽度");
    checkNear(r.getHeight(), 30.0, 1e-6, "CRect 高度");
    POS_2D c = r.getCenter();
    checkNear(c.x, 20.0, 1e-6, "CRect 中心 x");
    checkNear(c.y, 35.0, 1e-6, "CRect 中心 y");
    checkNear(r.getArea(), 600.0, 1e-6, "CRect 面积");

    Module m(7, "cell", 4.0f, 6.0f);
    checkNear(m.area, 24.0, 1e-6, "Module 构造时 area = width * height");
    m.coor = POS_2D(100.0f, 200.0f);
    POS_2D ur = m.getUR_2D();
    checkNear(ur.x, 104.0, 1e-6, "Module::getUR_2D x = coor.x + width");
    checkNear(ur.y, 206.0, 1e-6, "Module::getUR_2D y = coor.y + height");

    Pin pin;
    check(pin.module == NULL && pin.net == NULL, "Pin 默认不挂接模块/网络");
    checkNear(pin.offset.x, 0.0, 1e-12, "Pin 默认 offset x = 0");
    checkNear(pin.offset.y, 0.0, 1e-12, "Pin 默认 offset y = 0");

    Net net;
    check(net.netPins.empty(), "Net 初始为空");
}

} // anonymous namespace

int main()
{
    printf("任务5 单元测试\n");
    printf("==============\n");

    testBasicTypes();

    printf("\n==============\n");
    printf("通过 %d，失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
