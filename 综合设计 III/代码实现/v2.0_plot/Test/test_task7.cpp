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

// ---------------------------------------------------------------------------
// #3 行 / 自由段模型
// ---------------------------------------------------------------------------

/** 把 model 的段整理成便于比较的 (loSite, hiSite)。 */
vector<pair<int, int> > segPairs(const LegalizeModel &m)
{
    vector<pair<int, int> > v;
    for (size_t i = 0; i < m.segments.size(); ++i)
        v.push_back(make_pair(m.segments[i].loSite, m.segments[i].hiSite));
    return v;
}

void testModelNoObstacle()
{
    printf("[#3] 行/自由段：无障碍\n");

    PlaceData db;
    addRow(db, 100.0, 12.0, 0.0, 20);

    LegalizeModel m;
    buildLegalizeModel(db, m);

    check(m.rows.size() == 1, "一行生成一个 RowInfo");
    check(m.segments.size() == 1, "无障碍时一行只有一个自由段");
    check(m.rows[0].segmentCount == 1, "RowInfo.segmentCount = 1");
    check(m.segments[0].loSite == 0 && m.segments[0].hiSite == 20,
          "自由段覆盖整行 [0,20]");
    checkNear(m.segments[0].y, 100.0, 1e-12, "段 y = 行底边");
    checkNear(m.segments[0].origin, 0.0, 1e-12, "段 origin = 行起点");
    checkNear(m.segments[0].step, 1.0, 1e-12, "段 step = Sitewidth");
}

void testModelObstacle()
{
    printf("[#3] 行/自由段：终端障碍\n");

    PlaceData db;
    addRow(db, 100.0, 12.0, 0.0, 20);
    addCell(db, "t0", 2.0f, 12.0f, 8.0f, 100.0f, true);

    LegalizeModel m;
    buildLegalizeModel(db, m);

    vector<pair<int, int> > want;
    want.push_back(make_pair(0, 8));
    want.push_back(make_pair(10, 20));
    check(segPairs(m) == want, "终端 [8,10] 把行切成 [0,8] 和 [10,20]");

    // 障碍物不在这一行的 y 范围内：不应切分
    PlaceData db2;
    addRow(db2, 100.0, 12.0, 0.0, 20);
    addCell(db2, "t0", 2.0f, 12.0f, 8.0f, 200.0f, true);
    LegalizeModel m2;
    buildLegalizeModel(db2, m2);
    check(m2.segments.size() == 1, "y 不相交的终端不切分行");
}

void testModelMergeAndClip()
{
    printf("[#3] 行/自由段：合并与裁剪\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 20);
    addCell(db, "t0", 2.0f, 12.0f, 4.0f, 0.0f, true);
    addCell(db, "t1", 2.0f, 12.0f, 6.0f, 0.0f, true);

    LegalizeModel m;
    buildLegalizeModel(db, m);
    vector<pair<int, int> > want;
    want.push_back(make_pair(0, 4));
    want.push_back(make_pair(8, 20));
    check(segPairs(m) == want, "相邻障碍 [4,6]+[6,8] 合并为 [4,8]");

    // 障碍超出行的左右边界：先裁剪到行内
    PlaceData db2;
    addRow(db2, 0.0, 12.0, 0.0, 20);
    addCell(db2, "t0", 10.0f, 12.0f, -5.0f, 0.0f, true);
    LegalizeModel m2;
    buildLegalizeModel(db2, m2);
    check(m2.segments.size() == 1, "越界终端裁剪后只剩一个段");
    if (!m2.segments.empty())
        check(m2.segments[0].loSite == 5 && m2.segments[0].hiSite == 20,
              "裁剪后的左边界对齐到 site 5");
}

void testModelSiteStep()
{
    printf("[#3] 行/自由段：site 对齐\n");

    // step = 2，行宽 10 site；终端挡住 [5,7)
    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 10, 2.0);
    addCell(db, "t0", 2.0f, 12.0f, 5.0f, 0.0f, true);

    LegalizeModel m;
    buildLegalizeModel(db, m);

    vector<pair<int, int> > want;
    want.push_back(make_pair(0, 2));   // x ∈ [0,4]
    want.push_back(make_pair(4, 10));  // x ∈ [8,20]
    check(segPairs(m) == want, "step=2 时段端点对齐到 site 网格");

    // 障碍物边界不在 site 上：自由段向内取整
    PlaceData db2;
    addRow(db2, 0.0, 12.0, 0.0, 20, 1.0);
    addCell(db2, "t0", 1.0f, 12.0f, 3.5f, 0.0f, true);
    LegalizeModel m2;
    buildLegalizeModel(db2, m2);
    vector<pair<int, int> > want2;
    want2.push_back(make_pair(0, 3));
    want2.push_back(make_pair(5, 20));
    check(segPairs(m2) == want2, "非整数障碍边界向内取整，不留半个 site");
}

void testModelRowOrderAndEdges()
{
    printf("[#3] 行/自由段：排序与边界\n");

    PlaceData db;
    addRow(db, 200.0, 12.0, 0.0, 20);
    addRow(db, 100.0, 12.0, 0.0, 20);

    LegalizeModel m;
    buildLegalizeModel(db, m);
    check(m.rows.size() == 2, "两行都保留");
    checkNear(m.rows[0].y, 100.0, 1e-12, "rows 按 y 升序（先 100）");
    checkNear(m.rows[1].y, 200.0, 1e-12, "rows 按 y 升序（后 200）");

    // 终端盖满整行：行保留，但没有自由段
    PlaceData db2;
    addRow(db2, 0.0, 12.0, 0.0, 20);
    addCell(db2, "t0", 20.0f, 12.0f, 0.0f, 0.0f, true);
    LegalizeModel m2;
    buildLegalizeModel(db2, m2);
    check(m2.rows.size() == 1 && m2.rows[0].segmentCount == 0,
          "整行被挡时保留 RowInfo、segmentCount=0");
    check(m2.segments.empty(), "整行被挡时不生成自由段");

    // 空设计
    PlaceData empty;
    LegalizeModel me;
    buildLegalizeModel(empty, me);
    check(me.rows.empty() && me.segments.empty(), "空设计不生成行/段");
}

void testModelFixedNodeIsObstacle()
{
    printf("[#3] 行/自由段：db.Nodes 里的固定单元\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 20);

    // 手动放进 db.Nodes 且 isFixed=true（.pl 的 /FIXED 会这样）
    Module *m = new Module(0, "fixed_node", 4.0f, 12.0f);
    m->coor.x = 8.0f;
    m->coor.y = 0.0f;
    m->center.x = 10.0f;
    m->center.y = 6.0f;
    m->isFixed = true;
    db.Nodes.push_back(m);

    LegalizeModel model;
    buildLegalizeModel(db, model);
    vector<pair<int, int> > want;
    want.push_back(make_pair(0, 8));
    want.push_back(make_pair(12, 20));
    check(segPairs(model) == want, "db.Nodes 中 isFixed 单元也当障碍物");
}

} // namespace

int main()
{
    printf("=== task7 tests ===\n");
    testDataStructures();
    testModelNoObstacle();
    testModelObstacle();
    testModelMergeAndClip();
    testModelSiteStep();
    testModelRowOrderAndEdges();
    testModelFixedNodeIsObstacle();

    printf("\n结果: 通过 %d, 失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
