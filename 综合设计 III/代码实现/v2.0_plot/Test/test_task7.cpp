// ===========================================================================
// 任务7 单元测试
//
// 随开发逐步扩展：
//   #2  数据结构与测试框架冒烟
//   #3  行/自由段模型
//   #4  Abacus clump 行内优化
//   #5  候选段与主插入循环
//   #6  指标与 CLI 相关
//
// 约定同任务4/5/6：每个用例打印 PASS/FAIL，最后汇总；
// 有失败时返回 1，`ctest --output-on-failure` 能直接拦住回归。
// ===========================================================================

#include "abacus.h"
#include "legalize.h"
#include "myplace.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace std;
using namespace PLACEMENT;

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
    const bool ok = fabs(got - want) <= tol;
    if (!ok)
        printf("         got=%.12g want=%.12g tol=%.12g\n", got, want, tol);
    check(ok, name);
}

// ---------------------------------------------------------------------------
// 测试用最小 PlaceData 构造器
// ---------------------------------------------------------------------------

Module *addCell(PlaceData &db, const string &name, float w, float h,
                float x, float y, bool fixed = false)
{
    Module *m = new Module((int)db.Nodes.size() + (int)db.Terminals.size(),
                           name, w, h);
    m->coor.x = x;
    m->coor.y = y;
    m->center.x = x + 0.5f * w;
    m->center.y = y + 0.5f * h;
    m->isFixed = fixed;
    if (fixed) db.Terminals.push_back(m);
    else       db.Nodes.push_back(m);
    db.moduleMap[name] = m;
    return m;
}

SiteRow addRow(PlaceData &db, double bottom, double height,
               double origin, int sites, double step = 1.0)
{
    SiteRow r;
    r.bottom = bottom;
    r.height = height;
    r.step = step;
    r.start.x = (float)origin;
    r.start.y = (float)bottom;
    r.end.x = (float)(origin + sites * step);
    r.end.y = (float)(bottom + height);
    db.SiteRows.push_back(r);
    return r;
}

/** 建一个只含 <cell> 引脚的网络，便于 HPWL 测试。 */
Net *addPin(PlaceData &db, Module *m, float ox = 0.0f, float oy = 0.0f)
{
    Net *n = new Net();
    n->idx = (int)db.Nets.size();
    Pin *p = new Pin();
    p->module = m;
    p->net = n;
    p->offset.x = ox;
    p->offset.y = oy;
    n->netPins.push_back(p);
    m->modulePins.push_back(p);
    m->nets.push_back(n);
    db.Pins.push_back(p);
    db.Nets.push_back(n);
    return n;
}

/** 把一个网络连到两个单元上（两个引脚）。 */
void addNet2(PlaceData &db, Module *a, Module *b)
{
    Net *n = addPin(db, a);
    Pin *p = new Pin();
    p->module = b;
    p->net = n;
    p->offset.x = 0.0f;
    p->offset.y = 0.0f;
    n->netPins.push_back(p);
    b->modulePins.push_back(p);
    b->nets.push_back(n);
    db.Pins.push_back(p);
}

// ---------------------------------------------------------------------------
// #2 数据结构冒烟
// ---------------------------------------------------------------------------

void testDataStructures()
{
    printf("[#2] 数据结构\n");

    AbacusSegment seg;
    seg.loSite = 10;
    seg.hiSite = 110;
    check(seg.lengthSites() == 100, "AbacusSegment::lengthSites");

    AbacusCell c;
    check(c.m == NULL && c.widthSites == 0 && c.xSite == 0,
          "AbacusCell 默认值");

    LegalizeOptions opt;
    check(opt.rowWindow == 8, "默认 rowWindow = 8");
    check(opt.segmentsPerRow == 4, "默认 segmentsPerRow = 4");
    checkNear(opt.yWeight, 1.0, 1e-12, "默认 yWeight = 1.0");
    check(opt.checkBefore, "默认统计合法化前指标");

    LegalizeResult res;
    check(res.cells == 0 && res.unplaced == 0, "LegalizeResult 默认值");
    checkNear(res.before.rowAlignmentPct, 0.0, 1e-12,
              "LayoutMetrics 默认行对齐率 0");
}

} // namespace

int main()
{
    printf("=== task7 tests ===\n");
    testDataStructures();

    printf("\n结果: 通过 %d, 失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
