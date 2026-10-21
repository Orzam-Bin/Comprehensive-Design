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
#include <climits>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>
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

    // 解析器用所有行的并集算 chipRegion；测试里同步维护，
    // 否则 countOutOfCore 会把合成布局全判成越界
    if (db.SiteRows.size() == 1)
    {
        db.chipRegion.ll = POS_2D(r.start.x, r.start.y);
        db.chipRegion.ur = POS_2D(r.end.x, r.end.y);
    }
    else
    {
        db.chipRegion.ll.x = std::min(db.chipRegion.ll.x, r.start.x);
        db.chipRegion.ll.y = std::min(db.chipRegion.ll.y, r.start.y);
        db.chipRegion.ur.x = std::max(db.chipRegion.ur.x, r.end.x);
        db.chipRegion.ur.y = std::max(db.chipRegion.ur.y, r.end.y);
    }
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

// ---------------------------------------------------------------------------
// #4 Abacus clump
// ---------------------------------------------------------------------------

AbacusSegment makeSegment(int loSite, int hiSite, double step = 1.0,
                          double origin = 0.0, double y = 0.0)
{
    AbacusSegment s;
    s.loSite = loSite;
    s.hiSite = hiSite;
    s.step = step;
    s.origin = origin;
    s.y = y;
    return s;
}

AbacusCell makeCell(const string &name, double targetX, double width,
                    double step = 1.0)
{
    Module *m = new Module(0, name, (float)width, 12.0f);
    const int wSites = (int)ceil(width / step - 1e-9);
    return AbacusCell(m, targetX, wSites);
}

vector<int> xsites(const vector<AbacusCell> &cells)
{
    vector<int> v;
    for (size_t i = 0; i < cells.size(); ++i) v.push_back(cells[i].xSite);
    return v;
}

vector<int> ints(int a, int b, int c = INT_MIN, int d = INT_MIN)
{
    vector<int> v;
    v.push_back(a);
    v.push_back(b);
    if (c != INT_MIN) v.push_back(c);
    if (d != INT_MIN) v.push_back(d);
    return v;
}

void testClumpBasics()
{
    printf("[#4] clump：单 clump 与边界\n");

    AbacusSegment seg = makeSegment(0, 100);
    vector<AbacusCell> cells;
    cells.push_back(makeCell("a", 3.4, 10.0));
    double cost = -1.0;
    check(sweepSegment(seg, cells, &cost), "单单元可行");
    check(cells[0].xSite == 3, "单单元四舍五入到 site 3");
    checkNear(cost, 0.16, 1e-9, "单单元代价 = (3-3.4)²");

    vector<AbacusCell> left;
    left.push_back(makeCell("a", -50.0, 10.0));
    sweepSegment(makeSegment(0, 100), left, &cost);
    check(left[0].xSite == 0, "负目标靠左边界：x=0");

    vector<AbacusCell> right;
    right.push_back(makeCell("a", 200.0, 10.0));
    sweepSegment(makeSegment(0, 20), right, &cost);
    check(right[0].xSite == 10, "超右目标靠右边界：x=hi-width");

    vector<AbacusCell> over;
    over.push_back(makeCell("a", 0.0, 10.0));
    over.push_back(makeCell("b", 10.0, 10.0));
    over.push_back(makeCell("c", 20.0, 10.0));
    check(!sweepSegment(makeSegment(0, 20), over, &cost),
          "总宽超过段长时返回不可行");
}

void testClumpOverlap()
{
    printf("[#4] clump：重叠合并\n");

    // 两个单元目标都是 0：按名字 a、b 排序，b 被推到 10
    vector<AbacusCell> two;
    two.push_back(makeCell("a", 0.0, 10.0));
    two.push_back(makeCell("b", 0.0, 10.0));
    double cost = -1.0;
    sweepSegment(makeSegment(0, 100), two, &cost);
    check(xsites(two) == ints(0, 10), "两个同目标单元：0,10（按名字排序）");
    checkNear(cost, 100.0, 1e-9, "两个同目标单元代价 = 0² + 10²");

    // 三个连锁重叠：目标 0/5/10，宽 10
    vector<AbacusCell> three;
    three.push_back(makeCell("a", 0.0, 10.0));
    three.push_back(makeCell("b", 5.0, 10.0));
    three.push_back(makeCell("c", 10.0, 10.0));
    sweepSegment(makeSegment(0, 100), three, &cost);
    check(xsites(three) == ints(0, 10, 20), "三单元连锁合并：0,10,20");
    checkNear(cost, 125.0, 1e-9, "三单元代价 = 0 + 25 + 100");

    // 两个单元目标 0/8，合并后最优左边界从 0 开始
    vector<AbacusCell> pair;
    pair.push_back(makeCell("a", 0.0, 10.0));
    pair.push_back(makeCell("b", 8.0, 10.0));
    sweepSegment(makeSegment(0, 100), pair, &cost);
    check(xsites(pair) == ints(0, 10), "0/8 合并后仍从 0 开始");
    checkNear(cost, 4.0, 1e-9, "0/8 合并代价 = (10-8)²");

    // 不重叠时保持各自目标
    vector<AbacusCell> apart;
    apart.push_back(makeCell("a", 0.0, 10.0));
    apart.push_back(makeCell("b", 20.0, 10.0));
    sweepSegment(makeSegment(0, 100), apart, &cost);
    check(xsites(apart) == ints(0, 20), "不重叠时不合并");
    checkNear(cost, 0.0, 1e-9, "不重叠时代价为 0");
}

void testClumpSiteStep()
{
    printf("[#4] clump：site 网格\n");

    AbacusSegment seg = makeSegment(0, 50, 2.0, 0.0);
    vector<AbacusCell> cells;
    cells.push_back(makeCell("a", 7.0, 4.0, 2.0));
    double cost = -1.0;
    sweepSegment(seg, cells, &cost);
    check(cells[0].xSite == 4, "step=2 时 target 7 对齐到 site 4（x=8）");
    checkNear(cost, 1.0, 1e-9, "step=2 代价 = (8-7)²");

    // 带 origin 的段
    AbacusSegment seg2 = makeSegment(0, 50, 2.0, 10.0);
    vector<AbacusCell> c2;
    c2.push_back(makeCell("a", 10.0, 4.0, 2.0));
    sweepSegment(seg2, c2, &cost);
    check(c2[0].xSite == 0, "origin=10, target=10 → site 0");
}

void testEngineTrialCommit()
{
    printf("[#4] engine：trial / commit\n");

    AbacusSegment seg = makeSegment(0, 20);
    AbacusEngine eng;

    AbacusCell a = makeCell("a", 0.0, 10.0);
    double cost = -1.0;
    check(eng.trial(seg, a, &cost), "空段 trial 可行");
    check(seg.cells.empty(), "trial 不修改段");
    checkNear(cost, 0.0, 1e-9, "空段插入 target 0 代价 0");

    eng.commit(seg, a);
    check(seg.cells.size() == 1, "commit 后段内 1 个单元");
    check(seg.usedSites == 10, "commit 后 usedSites = 10");
    check(a.m->coor.x > -1e-6 && a.m->coor.x < 1e-6,
          "commit 写回 Module::coor.x");

    AbacusCell b = makeCell("b", 5.0, 10.0);
    check(eng.trial(seg, b, &cost), "非空段 trial 可行");
    checkNear(cost, 25.0, 1e-9, "插入 b 后整段代价 = 25");
    eng.commit(seg, b);
    check(seg.cells.size() == 2, "commit 后段内 2 个单元");
    check(seg.cells[0].m->name == "a" && seg.cells[1].m->name == "b",
          "段内按 targetX 排序");
    check(seg.usedSites == 20, "usedSites 累加到 20");

    // 不可行：段长 20 已用 20，再插 10
    AbacusCell c = makeCell("c", 30.0, 10.0);
    check(!eng.trial(seg, c, &cost), "段满时 trial 返回不可行");

    // 相同 targetX：插入顺序由名字决定，与提交先后无关
    AbacusSegment seg2 = makeSegment(0, 100);
    AbacusEngine eng2;
    eng2.commit(seg2, makeCell("b", 0.0, 10.0));
    eng2.commit(seg2, makeCell("a", 0.0, 10.0));
    check(seg2.cells.size() == 2, "同目标两个单元都已提交");
    check(seg2.cells[0].m->name == "a" && seg2.cells[1].m->name == "b",
          "同目标单元按名字排序（a 在前）");
    check(seg2.cells[0].xSite == 0 && seg2.cells[1].xSite == 10,
          "同目标单元位置 0,10");
}

// ---------------------------------------------------------------------------
// #5 端到端：候选段 + 主插入循环
// ---------------------------------------------------------------------------

bool overlapModuleRect(const Module *a, const Module *b)
{
    const double w = std::min((double)a->coor.x + a->width,
                              (double)b->coor.x + b->width) -
                     std::max((double)a->coor.x, (double)b->coor.x);
    const double h = std::min((double)a->coor.y + a->height,
                              (double)b->coor.y + b->height) -
                     std::max((double)a->coor.y, (double)b->coor.y);
    return w > 1e-9 && h > 1e-9;
}

int movableOverlapPairs(const PlaceData &db)
{
    int pairs = 0;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *a = db.Nodes[i];
        if (!a || a->isFixed) continue;
        for (size_t j = i + 1; j < db.Nodes.size(); ++j)
        {
            const Module *b = db.Nodes[j];
            if (!b || b->isFixed) continue;
            if (overlapModuleRect(a, b)) ++pairs;
        }
    }
    return pairs;
}

int fixedOverlapPairs(const PlaceData &db)
{
    int pairs = 0;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *a = db.Nodes[i];
        if (!a || a->isFixed) continue;
        for (size_t j = 0; j < db.Terminals.size(); ++j)
            if (overlapModuleRect(a, db.Terminals[j])) ++pairs;
    }
    return pairs;
}

/** 每个可移动单元是否都在某行的 [start,end] 内，且 x 对齐到 site。 */
bool allOnRowAndSite(const PlaceData &db, int *badRow, int *badSite)
{
    int br = 0, bs = 0;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m || m->isFixed) continue;

        bool rowOk = false;
        for (size_t r = 0; r < db.SiteRows.size(); ++r)
        {
            const SiteRow &sr = db.SiteRows[r];
            if (fabs((double)m->coor.y - sr.bottom) > 1e-3) continue;
            if ((double)m->height > sr.height + 1e-6) continue;
            if ((double)m->coor.x < sr.start.x - 1e-3) continue;
            if ((double)m->coor.x + m->width > sr.end.x + 1e-3) continue;

            const double u = ((double)m->coor.x - sr.start.x) / sr.step;
            if (fabs(u - round(u)) > 1e-3) ++bs;
            rowOk = true;
            break;
        }
        if (!rowOk) ++br;
    }
    if (badRow) *badRow = br;
    if (badSite) *badSite = bs;
    return br == 0 && bs == 0;
}

void testLegalizeSingleRow()
{
    printf("[#5] 端到端：单行重叠\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);
    addCell(db, "a", 10.0f, 12.0f, 0.0f, 3.0f);
    addCell(db, "b", 10.0f, 12.0f, 0.0f, 3.0f);
    addCell(db, "c", 10.0f, 12.0f, 0.0f, 3.0f);

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "单行重叠：合法化成功");
    check(res.unplaced == 0 && res.unsupported == 0,
          "单行重叠：无 unplaced/unsupported");
    check(movableOverlapPairs(db) == 0, "单行重叠：重叠对数 = 0");
    check(fixedOverlapPairs(db) == 0, "单行重叠：与固定终端重叠 = 0");

    int badRow = -1, badSite = -1;
    check(allOnRowAndSite(db, &badRow, &badSite),
          "单行重叠：全部在行上且 site 对齐");
    check(badRow == 0 && badSite == 0, "单行重叠：badRow/badSite 为 0");

    checkNear(db.Nodes[0]->coor.x, 0.0, 1e-3, "a 在 x=0");
    checkNear(db.Nodes[1]->coor.x, 10.0, 1e-3, "b 在 x=10");
    checkNear(db.Nodes[2]->coor.x, 20.0, 1e-3, "c 在 x=20");
    checkNear(db.Nodes[0]->coor.y, 0.0, 1e-3, "a 吸附到行 y=0");

    checkNear(res.displacementL1,
              (10.0 + 3.0) + (20.0 + 3.0) + 3.0, 1e-3,
              "总位移 L1 = 10+3 + 20+3 + 3");
}

void testLegalizeObstacle()
{
    printf("[#5] 端到端：固定终端障碍\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);
    addCell(db, "t", 20.0f, 12.0f, 40.0f, 0.0f, true);
    addCell(db, "a", 10.0f, 12.0f, 35.0f, 0.0f);
    addCell(db, "b", 10.0f, 12.0f, 40.0f, 0.0f);
    addCell(db, "c", 10.0f, 12.0f, 41.0f, 0.0f);

    const float tx = db.Terminals[0]->coor.x;

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "障碍场景：合法化成功");
    if (movableOverlapPairs(db) != 0)
    {
        for (size_t i = 0; i < db.Nodes.size(); ++i)
            printf("         %s x=%.3f y=%.3f w=%.3f\n",
                   db.Nodes[i]->name.c_str(), db.Nodes[i]->coor.x,
                   db.Nodes[i]->coor.y, db.Nodes[i]->width);
    }
    check(movableOverlapPairs(db) == 0, "障碍场景：单元之间无重叠");
    check(fixedOverlapPairs(db) == 0, "障碍场景：单元不压固定终端");
    check(allOnRowAndSite(db, NULL, NULL), "障碍场景：全部在行/site 上");
    checkNear(db.Terminals[0]->coor.x, tx, 1e-6, "固定终端坐标不变");

    bool cross = false;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (m->coor.x < 40.0 && m->coor.x + m->width > 40.0) cross = true;
    }
    check(!cross, "没有单元跨过终端左边界 40");
}

void testLegalizeMultiRow()
{
    printf("[#5] 端到端：多行回退\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 20);
    addRow(db, 12.0, 12.0, 0.0, 20);
    addCell(db, "a", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "b", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "c", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "d", 10.0f, 12.0f, 0.0f, 0.0f);

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "两行：合法化成功");
    check(res.unplaced == 0, "两行：无 unplaced");
    check(movableOverlapPairs(db) == 0, "两行：无重叠");
    check(allOnRowAndSite(db, NULL, NULL), "两行：全部在行/site 上");

    int row0 = 0, row1 = 0;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        if (fabs((double)db.Nodes[i]->coor.y - 0.0) < 1e-3) ++row0;
        else if (fabs((double)db.Nodes[i]->coor.y - 12.0) < 1e-3) ++row1;
    }
    check(row0 == 2 && row1 == 2, "两行：每行 2 个单元（第一行满后回退）");
}

void testLegalizeSiteStep()
{
    printf("[#5] 端到端：step=2\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 50, 2.0);
    addCell(db, "a", 4.0f, 12.0f, 5.0f, 0.0f);
    addCell(db, "b", 4.0f, 12.0f, 5.0f, 0.0f);
    addCell(db, "c", 4.0f, 12.0f, 5.0f, 0.0f);

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "step=2：合法化成功");
    check(movableOverlapPairs(db) == 0, "step=2：无重叠");

    int bad = 0;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const double u = (double)db.Nodes[i]->coor.x / 2.0;
        if (fabs(u - round(u)) > 1e-3) ++bad;
    }
    check(bad == 0, "step=2：所有 x 落在 2 的网格上");
}

void testLegalizeIdempotent()
{
    printf("[#5] 端到端：幂等性\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);
    addCell(db, "a", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "b", 10.0f, 12.0f, 3.0f, 0.0f);
    addCell(db, "c", 10.0f, 12.0f, 6.0f, 0.0f);
    addCell(db, "d", 10.0f, 12.0f, 9.0f, 0.0f);
    addCell(db, "e", 10.0f, 12.0f, 12.0f, 0.0f);

    LegalizeOptions opt;
    LegalizeResult r1;
    check(legalize(db, opt, r1) == 0, "幂等性：第一次成功");
    check(movableOverlapPairs(db) == 0, "幂等性：第一次无重叠");

    LegalizeResult r2;
    check(legalize(db, opt, r2) == 0, "幂等性：第二次成功");
    checkNear(r2.displacementL1, 0.0, 1e-3,
              "幂等性：第二次总位移约为 0");
}

void testLegalizeEdgeCases()
{
    printf("[#5] 端到端：边界\n");

    // 高于行高的单元：计入 unsupported，不移动
    PlaceData tall;
    addRow(tall, 0.0, 12.0, 0.0, 100);
    Module *big = addCell(tall, "macro", 20.0f, 24.0f, 10.0f, 10.0f);
    LegalizeOptions opt;
    LegalizeResult rt;
    legalize(tall, opt, rt);
    check(rt.unsupported == 1, "高于行高的单元计入 unsupported");
    checkNear(big->coor.x, 10.0, 1e-6, "unsupported 单元不被移动");

    // 空设计
    PlaceData empty;
    LegalizeResult re;
    check(legalize(empty, opt, re) == 0, "空设计返回成功");
    check(re.cells == 0 && re.rows == 0 && re.segments == 0,
          "空设计指标为 0");
}

void testLegalizeHPWL()
{
    printf("[#5] 端到端：HPWL\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);
    Module *a = addCell(db, "a", 10.0f, 12.0f, 0.0f, 0.0f);
    Module *b = addCell(db, "b", 10.0f, 12.0f, 0.0f, 0.0f);
    addNet2(db, a, b);

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "HPWL 场景：成功");
    checkNear(res.hpwlBefore, 0.0, 1e-6, "合法化前 HPWL = 0（两单元重合）");
    checkNear(res.hpwlAfter, 10.0, 1e-6,
              "合法化后 HPWL = 10（中心相距 10）");
    check(res.hpwlDeltaPct >= 0.0, "HPWL 变化率非负");
}

// ---------------------------------------------------------------------------
// #6 指标扫描
// ---------------------------------------------------------------------------

void testMeasureLayout()
{
    printf("[#6] measureLayout：对齐与重叠\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);
    addCell(db, "a", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "b", 10.0f, 12.0f, 5.0f, 0.0f);   // 与 a 重叠 5×12
    addCell(db, "t", 10.0f, 12.0f, 20.0f, 0.0f, true);
    addCell(db, "c", 10.0f, 12.0f, 25.0f, 0.0f);  // 与 t 重叠 5×12

    LayoutMetrics m = measureLayout(db);
    checkNear(m.rowAlignmentPct, 100.0, 1e-9, "行对齐率 100%");
    checkNear(m.siteAlignmentPct, 100.0, 1e-9, "site 对齐率 100%");
    check(m.outOfCore == 0, "越界单元 0");
    check(m.overlapPairs == 1, "可移动重叠对数 = 1");
    checkNear(m.overlapArea, 60.0, 1e-9, "可移动重叠面积 = 5×12");
    check(m.fixedOverlapPairs == 1, "可移动–固定重叠对数 = 1");
    checkNear(m.fixedOverlapArea, 60.0, 1e-9, "可移动–固定重叠面积 = 5×12");

    // 不在行上的单元：行/site 对齐率下降，越界计数仍按 chipRegion
    PlaceData db2;
    addRow(db2, 0.0, 12.0, 0.0, 100);
    addCell(db2, "a", 10.0f, 12.0f, 0.0f, 3.0f);
    LayoutMetrics m2 = measureLayout(db2);
    checkNear(m2.rowAlignmentPct, 0.0, 1e-9, "y 不在行上：行对齐率 0");
    checkNear(m2.siteAlignmentPct, 0.0, 1e-9, "未行对齐时 site 对齐率 0");
}

void testLegalizeResultMetrics()
{
    printf("[#6] legalize 前后指标\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);
    addCell(db, "a", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "b", 10.0f, 12.0f, 0.0f, 0.0f);
    addCell(db, "c", 10.0f, 12.0f, 0.0f, 0.0f);

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "指标场景：合法化成功");

    check(res.before.overlapPairs == 3, "合法化前有 3 对重叠");
    check(res.before.overlapArea > 0.0, "合法化前重叠面积 > 0");
    checkNear(res.before.rowAlignmentPct, 100.0, 1e-9,
              "合法化前行已对齐（y 本来就是行底边）");

    check(res.after.overlapPairs == 0, "合法化后重叠对数 = 0");
    checkNear(res.after.overlapArea, 0.0, 1e-9, "合法化后重叠面积 = 0");
    checkNear(res.after.rowAlignmentPct, 100.0, 1e-9, "合法化后行对齐 100%");
    checkNear(res.after.siteAlignmentPct, 100.0, 1e-9, "合法化后 site 对齐 100%");
    check(res.after.outOfCore == 0, "合法化后越界 0");
    check(res.after.fixedOverlapPairs == 0, "合法化后固定重叠 0");
}

void testSaveFixedTag()
{
    printf("[#7] 保存 /FIXED 标记\n");

    PlaceData db;
    addRow(db, 0.0, 12.0, 0.0, 100);

    Module *fixedNode = new Module(0, "fixed_node", 10.0f, 12.0f);
    fixedNode->coor.x = 20.0f;
    fixedNode->coor.y = 0.0f;
    fixedNode->center.x = 25.0f;
    fixedNode->center.y = 6.0f;
    fixedNode->isFixed = true;
    db.Nodes.push_back(fixedNode);

    addCell(db, "movable", 10.0f, 12.0f, 0.0f, 0.0f);

    const char *path = "/tmp/task7_save_test.pl";
    check(PLACEMENT::savePlacement(db, path) == 0, "savePlacement 返回成功");

    std::ifstream fin(path);
    std::string line;
    bool fixedTag = false, movableTag = false;
    while (std::getline(fin, line))
    {
        if (line.find("fixed_node") != std::string::npos &&
            line.find("/FIXED") != std::string::npos)
            fixedTag = true;
        if (line.find("movable") != std::string::npos &&
            line.find("/FIXED") == std::string::npos)
            movableTag = true;
    }
    check(fixedTag, "db.Nodes 中 isFixed 的单元写回 /FIXED");
    check(movableTag, "可移动单元不写 /FIXED");
}

void testLegalizeDenseRandom()
{
    printf("[#7] 端到端：随机密集布局\n");

    PlaceData db;
    const int nRows = 10;
    const int sites = 100;
    for (int r = 0; r < nRows; ++r)
        addRow(db, 12.0 * r, 12.0, 0.0, sites);

    // 固定种子的 LCG，保证可复现；目标 x/y 都随机撒在区域内
    unsigned state = 20261021u;
    const int nCells = 150;
    for (int i = 0; i < nCells; ++i)
    {
        state = state * 1664525u + 1013904223u;
        const double x = (double)(state % (sites * 4)) / 4.0;
        state = state * 1664525u + 1013904223u;
        const double y = (double)(state % (nRows * 12));
        char name[32];
        snprintf(name, sizeof(name), "r%03d", i);
        addCell(db, name, 5.0f, 12.0f, (float)x, (float)y);
    }

    LegalizeOptions opt;
    LegalizeResult res;
    check(legalize(db, opt, res) == 0, "随机密集：合法化成功");
    check(res.unplaced == 0, "随机密集：无 unplaced");
    check(movableOverlapPairs(db) == 0, "随机密集：无重叠");
    check(allOnRowAndSite(db, NULL, NULL), "随机密集：行/site 对齐");
    check(res.after.outOfCore == 0, "随机密集：不越界");
}

void testLegalizeNoRows()
{
    printf("[#7] 端到端：没有行\n");

    PlaceData db;
    Module *m = addCell(db, "a", 10.0f, 12.0f, 0.0f, 0.0f);

    LegalizeOptions opt;
    LegalizeResult res;
    const int rc = legalize(db, opt, res);
    check(rc != 0, "没有行时返回失败");
    check(res.unsupported == 1, "没有行时单元计入 unsupported");
    checkNear(m->coor.x, 0.0, 1e-6, "没有行时单元不被移动");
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
    testClumpBasics();
    testClumpOverlap();
    testClumpSiteStep();
    testEngineTrialCommit();
    testLegalizeSingleRow();
    testLegalizeObstacle();
    testLegalizeMultiRow();
    testLegalizeSiteStep();
    testLegalizeIdempotent();
    testLegalizeEdgeCases();
    testLegalizeHPWL();
    testMeasureLayout();
    testLegalizeResultMetrics();
    testSaveFixedTag();
    testLegalizeDenseRandom();
    testLegalizeNoRows();

    printf("\n结果: 通过 %d, 失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
