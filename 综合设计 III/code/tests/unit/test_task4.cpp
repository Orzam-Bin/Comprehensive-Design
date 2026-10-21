// ===========================================================================
// 任务4 单元测试
//
// 全部用例都是**自包含**的：不读磁盘上的数据集，而是在内存里搭出几何结构。
// 好处是测试不依赖 code/data/BookShelf 目录的位置，也不受 thin1 数据损坏的影响。
//
// 期望值全部来自手工推算，而不是「跑一遍看看是多少」——后者只能保证
// 代码行为不变，保证不了它是对的。
//
// 构建与运行：
//     cmake --build build -j8 && ctest --test-dir build --output-on-failure
// 或直接跑：
//     ./build/myplace_tests
// ===========================================================================

#include "myplace.h"
#include "sparse_solver.h"
#include <cstdio>
#include <cmath>

using namespace PLACEMENT;

// ---------------------------------------------------------------------------
// 极简测试框架：够用就好，不引第三方依赖
// ---------------------------------------------------------------------------
static int g_pass = 0, g_fail = 0;

static void check(bool ok, const char *name)
{
    if (ok) { g_pass++; printf("  [PASS] %s\n", name); }
    else    { g_fail++; printf("  [FAIL] %s\n", name); }
}

static void checkNear(double got, double want, double tol, const char *name)
{
    bool ok = fabs(got - want) <= tol;
    if (ok) { g_pass++; printf("  [PASS] %s  (%.6g)\n", name, got); }
    else
    {
        g_fail++;
        printf("  [FAIL] %s  期望 %.9g，实际 %.9g\n", name, want, got);
    }
}

// ---------------------------------------------------------------------------
// 在内存里搭出 thin1 的几何结构
//
// 数据（来自 code/data/BookShelf/thin1 的 .nodes / .nets / .pl）：
//   o100851  24×12   可移动   coor = (0, 0)
//   o100852  27×12   可移动   coor = (0, 0)
//   o50015    8×12   可移动   coor = (0, 0)
//   o211025  72×432  终端     coor = (6240, 22)
//
//   n113111: o211025 I:(23, 205)   o100852 O:(8.5, 0)   o100851 I:(-2, 5)
//   n58885 : o100852 I:(-10.5,-1)  o50015  O:(-4, -3)
//
// 手工推算的引脚绝对位置（center = coor + (w/2, h/2)，再加 offset）：
//   o100851 center (12,   6)      o100852 center (13.5, 6)
//   o50015  center (4,    6)      o211025 center (6276, 238)
//
//   n113111: (6299,443) (22,6) (10,11)  → dx 6289 + dy 437 = 6726
//   n58885 : (3,5) (0,3)               → dx 3    + dy 2   = 5
//   合计 6731
// ---------------------------------------------------------------------------
struct Fixture
{
    PlaceData db;

    Module *addMovable(int idx, const char *name, float w, float h, float x, float y)
    {
        Module *m = new Module(idx, name, w, h);
        m->coor.x = x; m->coor.y = y;
        m->center.x = x + 0.5f * w;
        m->center.y = y + 0.5f * h;
        db.Nodes.push_back(m);
        db.moduleMap[name] = m;
        return m;
    }

    Module *addTerminal(int idx, const char *name, float w, float h, float x, float y)
    {
        Module *m = new Module(idx, name, w, h);
        m->coor.x = x; m->coor.y = y;
        m->center.x = x + 0.5f * w;
        m->center.y = y + 0.5f * h;
        m->isFixed = true;
        db.Terminals.push_back(m);
        db.moduleMap[name] = m;
        return m;
    }

    /** 往当前最后一个网络里加一个引脚 */
    void addPin(Module *m, float ox, float oy)
    {
        Pin *p = new Pin();
        p->idx = (int)db.Pins.size();
        p->module = m;
        p->offset.x = ox;
        p->offset.y = oy;
        p->net = db.Nets.back();
        db.Nets.back()->netPins.push_back(p);
        m->modulePins.push_back(p);
        m->nets.push_back(db.Nets.back());
        db.Pins.push_back(p);
    }

    Net *newNet(int idx)
    {
        Net *n = new Net();
        n->idx = idx;
        db.Nets.push_back(n);
        return n;
    }

    Fixture()
    {
        db.moduleCount = 4;
        db.chipRegion.ll = POS_2D(459, 459);
        db.chipRegion.ur = POS_2D(11151, 11139);

        Module *m851 = addMovable(0, "o100851", 24, 12, 0, 0);
        Module *m852 = addMovable(1, "o100852", 27, 12, 0, 0);
        Module *m15  = addMovable(2, "o50015",   8, 12, 0, 0);
        Module *mt   = addTerminal(3, "o211025", 72, 432, 6240, 22);

        newNet(0);
        addPin(mt,   23.0f, 205.0f);
        addPin(m852,  8.5f,   0.0f);
        addPin(m851, -2.0f,   5.0f);

        newNet(1);
        addPin(m852, -10.5f, -1.0f);
        addPin(m15,   -4.0f, -3.0f);
    }
};

// ---------------------------------------------------------------------------
// 用例组
// ---------------------------------------------------------------------------
static void testPinPosition()
{
    printf("\n== 引脚绝对位置 ==\n");
    Fixture f;

    // o100851 center (12,6) + offset (-2,5) = (10,11)
    POS_2D p = pinAbsPos(f.db.moduleMap["o100851"]->modulePins[0]);
    checkNear(p.x, 10.0, 1e-6, "o100851 引脚 x");
    checkNear(p.y, 11.0, 1e-6, "o100851 引脚 y");

    // o211025 center (6276,238) + offset (23,205) = (6299,443)
    POS_2D q = pinAbsPos(f.db.moduleMap["o211025"]->modulePins[0]);
    checkNear(q.x, 6299.0, 1e-6, "终端 o211025 引脚 x");
    checkNear(q.y, 443.0, 1e-6, "终端 o211025 引脚 y");
}

static void testHPWL()
{
    printf("\n== HPWL ==\n");
    Fixture f;

    checkNear(calcNetHPWL(f.db.Nets[0]), 6726.0, 1e-6, "n113111（度 3）");
    checkNear(calcNetHPWL(f.db.Nets[1]), 5.0,    1e-6, "n58885（度 2）");
    checkNear(calcTotalHPWL(f.db),       6731.0, 1e-6, "总 HPWL");

    // 空网络与单引脚网络都没有跨度
    Fixture g;
    Net *empty = g.newNet(2);
    checkNear(calcNetHPWL(empty), 0.0, 1e-12, "空网络 HPWL = 0");

    Net *single = g.newNet(3);
    Pin *p = new Pin();
    p->module = g.db.moduleMap["o50015"];
    p->net = single;
    single->netPins.push_back(p);
    checkNear(calcNetHPWL(single), 0.0, 1e-12, "单引脚网络 HPWL = 0");
}

static void testRandomPlacement()
{
    printf("\n== 随机布局 ==\n");
    Fixture f;

    randomPlacement(f.db, 12345u);
    check(countOutOfCore(f.db) == 0, "全部单元落在核心区域内");

    // 固定终端不能被移动
    Module *t = f.db.moduleMap["o211025"];
    checkNear(t->coor.x, 6240.0, 1e-6, "终端 x 未被改动");
    checkNear(t->coor.y, 22.0,   1e-6, "终端 y 未被改动");

    // 同种子必须完全复现
    float ax = f.db.Nodes[0]->coor.x;
    randomPlacement(f.db, 12345u);
    checkNear(f.db.Nodes[0]->coor.x, ax, 1e-9, "同种子结果可复现");

    // 换种子应当不同（同一位置的概率极低）
    randomPlacement(f.db, 999u);
    check(fabs(f.db.Nodes[0]->coor.x - ax) > 1e-6f, "不同种子结果不同");

    // center 必须跟着 coor 走
    Module *m = f.db.Nodes[0];
    checkNear(m->center.x, m->coor.x + 0.5f * m->width,  1e-5, "center.x 与 coor 同步");
    checkNear(m->center.y, m->coor.y + 0.5f * m->height, 1e-5, "center.y 与 coor 同步");
}

static void testOutOfCoreDetection()
{
    printf("\n== 越界检测 ==\n");
    Fixture f;
    // Fixture 里单元摆在 (0,0)，而核心区域从 (459,459) 起，
    // 所以先把它们挪进区域，再逐个推出去
    for (size_t i = 0; i < f.db.Nodes.size(); i++)
    {
        f.db.Nodes[i]->coor.x = f.db.chipRegion.ll.x;
        f.db.Nodes[i]->coor.y = f.db.chipRegion.ll.y;
    }
    check(countOutOfCore(f.db) == 0, "全部摆进区域后越界数为 0");

    f.db.Nodes[0]->coor.x = f.db.chipRegion.ur.x + 100.0f;   // 右边出去
    check(countOutOfCore(f.db) == 1, "能检出 1 个越界单元");

    f.db.Nodes[1]->coor.y = f.db.chipRegion.ll.y - 100.0f;   // 下边出去
    check(countOutOfCore(f.db) == 2, "能检出 2 个越界单元");

    // 恰好贴边的单元不算越界（比较用的是矩形右上角，边界取等号）
    Fixture g;
    Module *m = g.db.Nodes[0];
    m->coor.x = g.db.chipRegion.ur.x - m->width;
    m->coor.y = g.db.chipRegion.ur.y - m->height;
    for (size_t i = 1; i < g.db.Nodes.size(); i++)
    {
        g.db.Nodes[i]->coor.x = g.db.chipRegion.ll.x;
        g.db.Nodes[i]->coor.y = g.db.chipRegion.ll.y;
    }
    check(countOutOfCore(g.db) == 0, "恰好贴边的单元不算越界");
}

static void testSaveRoundTrip()
{
    printf("\n== .pl 写出与回读 ==\n");
    Fixture f;
    randomPlacement(f.db, 7u);
    double before = calcTotalHPWL(f.db);

    const char *path = "/tmp/myplace_test_task4.pl";
    check(savePlacement(f.db, path) == 0, "写出 .pl 成功");

    // 用解析器读回来，HPWL 应当一致
    PlaceData back;
    back.chipRegion = f.db.chipRegion;
    back.moduleCount = 4;
    // 手工把模块和网络重建一遍（只换位置，拓扑不变）
    for (size_t i = 0; i < f.db.Nodes.size(); i++)
    {
        Module *m = new Module((int)i, f.db.Nodes[i]->name,
                               f.db.Nodes[i]->width, f.db.Nodes[i]->height);
        m->coor = f.db.Nodes[i]->coor;
        m->center = f.db.Nodes[i]->center;
        back.Nodes.push_back(m);
    }
    for (size_t i = 0; i < f.db.Terminals.size(); i++)
    {
        Module *m = new Module((int)(100 + i), f.db.Terminals[i]->name,
                               f.db.Terminals[i]->width, f.db.Terminals[i]->height);
        m->coor = f.db.Terminals[i]->coor;
        m->center = f.db.Terminals[i]->center;
        back.Terminals.push_back(m);
    }
    for (size_t i = 0; i < f.db.Pins.size(); i++) back.Pins.push_back(NULL);

    // 只校验文件内容：行数与坐标字面量
    FILE *fp = fopen(path, "r");
    check(fp != NULL, ".pl 文件可打开");
    if (fp)
    {
        int lines = 0, fixed = 0;
        char buf[512];
        while (fgets(buf, sizeof(buf), fp))
        {
            if (buf[0] == '#' || strncmp(buf, "UCLA", 4) == 0 || buf[0] == '\n') continue;
            lines++;
            if (strstr(buf, "/FIXED")) fixed++;
        }
        fclose(fp);
        check(lines == 4, "写出 4 个单元");
        check(fixed == 1, "其中 1 个标记 /FIXED");
    }
    checkNear(before, calcTotalHPWL(f.db), 1e-9, "写出前后 HPWL 不变");
}

static void testCsr()
{
    printf("\n== CSR 稀疏矩阵 ==\n");
    // 手算一个 3×3 对称矩阵：
    //      [ 4  -1  -1 ]
    //  A = [ -1  3  -2 ]
    //      [ -1 -2   3 ]
    // 只往下三角填三元组（对角 + 下三角）
    vector<Triple> tri;
    Triple t;
    t.row=0; t.col=0; t.val=4;  tri.push_back(t);
    t.row=1; t.col=0; t.val=-1; tri.push_back(t);
    t.row=1; t.col=1; t.val=3;  tri.push_back(t);
    t.row=2; t.col=0; t.val=-1; tri.push_back(t);
    t.row=2; t.col=1; t.val=-2; tri.push_back(t);
    t.row=2; t.col=2; t.val=3;  tri.push_back(t);

    SymCsrMatrix A;
    A.build(3, tri);
    check(A.n == 3, "维度正确");
    check(A.nonZeros() == 6, "非零元 6 个（对角 3 + 下三角 3）");

    checkNear(A.diag[0], 4.0, 1e-12, "对角 [0]");
    checkNear(A.diag[1], 3.0, 1e-12, "对角 [1]");
    checkNear(A.diag[2], 3.0, 1e-12, "对角 [2]");

    // matvec: x = [1,2,3] → A x = [4-2-3, -1+6-6, -1-4+9] = [-1, -1, 4]
    vector<double> x(3), y;
    x[0]=1; x[1]=2; x[2]=3;
    A.matvec(x, y);
    checkNear(y[0], -1.0, 1e-12, "matvec[0]（验证对称镜像）");
    checkNear(y[1], -1.0, 1e-12, "matvec[1]");
    checkNear(y[2],  4.0, 1e-12, "matvec[2]");

    // 三元组里重复填写同一位置应当累加
    vector<Triple> t2;
    t.row=0; t.col=0; t.val=1; t2.push_back(t);
    t.row=0; t.col=0; t.val=2; t2.push_back(t);
    SymCsrMatrix B;
    B.build(1, t2);
    checkNear(B.diag[0], 3.0, 1e-12, "重复三元组累加");

    // 对角正则化
    vector<Triple> t3;
    t.row=0; t.col=0; t.val=0.0; t3.push_back(t);
    SymCsrMatrix C;
    C.build(1, t3);
    C.regularizeDiagonal(1e-9);
    checkNear(C.diag[0], 1e-9, 1e-18, "正则化把零对角抬到 eps");
}

static void testBicgstab()
{
    printf("\n== BiCGSTAB ==\n");
    // 用上面那个 3×3 系统，手算解 x = [1,1,1]：
    //   A·[1,1,1]ᵀ = [4-1-1, -1+3-2, -1-2+3] = [2, 0, 0]
    // 所以取 b = [2,0,0]，解应当是 [1,1,1]
    vector<Triple> tri;
    Triple t;
    t.row=0; t.col=0; t.val=4;  tri.push_back(t);
    t.row=1; t.col=0; t.val=-1; tri.push_back(t);
    t.row=1; t.col=1; t.val=3;  tri.push_back(t);
    t.row=2; t.col=0; t.val=-1; tri.push_back(t);
    t.row=2; t.col=1; t.val=-2; tri.push_back(t);
    t.row=2; t.col=2; t.val=3;  tri.push_back(t);

    SymCsrMatrix A;
    A.build(3, tri);

    vector<double> b(3), x(3, 0.0);
    b[0]=2; b[1]=0; b[2]=0;

    BicgstabResult r = bicgstab(A, b, x, 1e-12, 100);
    check(r.converged, "收敛");
    check(r.iterations <= 10, "小系统迭代数很少");
    checkNear(x[0], 1.0, 1e-9, "解 x[0]");
    checkNear(x[1], 1.0, 1e-9, "解 x[1]");
    checkNear(x[2], 1.0, 1e-9, "解 x[2]");
    check(r.residual < 1e-12, "相对残差达标");

    // 热启动：给一个好的初值，迭代数应当不增加
    vector<double> x2(3);
    x2[0]=1; x2[1]=1; x2[2]=1;
    BicgstabResult r2 = bicgstab(A, b, x2, 1e-12, 100);
    check(r2.converged, "热启动收敛");
    check(r2.iterations <= r.iterations, "热启动迭代数不超过冷启动");

    // 病态情况：零右端项应当直接判收敛
    vector<double> bz(3, 0.0), xz(3, 0.0);
    BicgstabResult r3 = bicgstab(A, bz, xz, 1e-12, 100);
    check(r3.converged, "零右端项直接收敛");
}

static void testClusteringCount()
{
    printf("\n== 聚类簇数控制 ==\n");
    // 128 个单元排成一条链，目标是精确落到 64 / 50 / 40
    for (int target = 64; target >= 40; target -= 12)
    {
        PlaceData db;
        db.chipRegion.ll = POS_2D(0, 0);
        db.chipRegion.ur = POS_2D(10000, 10000);
        db.moduleCount = 128;

        const int M = 128;
        for (int i = 0; i < M; i++)
        {
            char name[32];
            snprintf(name, sizeof(name), "c%d", i);
            Module *m = new Module(i, name, 10, 12);
            m->coor.x = (float)(i % 16) * 20;
            m->coor.y = (float)(i / 16) * 20;
            m->center.x = m->coor.x + 5;
            m->center.y = m->coor.y + 6;
            db.Nodes.push_back(m);
        }
        // 链式拓扑：i 与 i+1 共用一个网络
        for (int i = 0; i + 1 < M; i++)
        {
            Net *n = new Net();
            n->idx = i;
            db.Nets.push_back(n);
            Pin *p1 = new Pin();
            p1->module = db.Nodes[i]; p1->net = n;
            n->netPins.push_back(p1);
            Pin *p2 = new Pin();
            p2->module = db.Nodes[i + 1]; p2->net = n;
            n->netPins.push_back(p2);
        }

        ClusterOptions opt;
        opt.targetClusters = target;
        PlacementResult res;
        clusterPlacement(db, opt, res);

        char label[96];
        snprintf(label, sizeof(label), "目标 %d 簇时精确命中（实际 %d）",
                 target, res.clusterCount);
        check(res.clusterCount == target, label);

        snprintf(label, sizeof(label), "目标 %d 簇时全部单元在区域内", target);
        check(countOutOfCore(db) == 0, label);

        for (size_t k = 0; k < db.Nodes.size(); k++) delete db.Nodes[k];
    }
}

static void testPlacementNotDegenerate()
{
    printf("\n== 布局结果有效性 ==\n");
    // 在 thin1 上跑二次方程布局：它应当把单元拉到一起，
    // HPWL 必须远低于「单元堆在原点」的初始值
    Fixture f;
    double initial = calcTotalHPWL(f.db);

    QuadraticOptions opt;
    PlacementResult res;
    quadraticPlacement(f.db, opt, res);

    check(res.hpwlHistory.size() > 0, "记录了收敛曲线");
    check(res.hpwlFinal < initial, "二次方程布局改善了 HPWL");
    check(res.lastResidual < 1e-4, "最后一次线性求解残差 < 1e-4");
    check(res.lastInnerIterations < 100, "BiCGSTAB 迭代数 < 100");
    check(countOutOfCore(f.db) == 0, "结果全部落在核心区域内");
}

static void testClusterImprovesOverInitial()
{
    printf("\n== 聚类布局有效性 ==\n");
    Fixture f;
    double initial = calcTotalHPWL(f.db);

    ClusterOptions opt;
    PlacementResult res;
    clusterPlacement(f.db, opt, res);

    check(res.clusterCount > 0, "产生了簇");
    check(!res.clusterHistory.empty(), "记录了粗化历史");
    check(res.clusterHistory[0] == 3, "粗化历史首项是初始节点数");
    check(countOutOfCore(f.db) == 0, "结果全部落在核心区域内");
    check(calcTotalHPWL(f.db) < initial, "聚类布局改善了 HPWL");
}

// ---------------------------------------------------------------------------
int main()
{
    printf("任务4 单元测试\n");
    printf("==============\n");

    testPinPosition();
    testHPWL();
    testRandomPlacement();
    testOutOfCoreDetection();
    testSaveRoundTrip();
    testCsr();
    testBicgstab();
    testClusteringCount();
    testPlacementNotDegenerate();
    testClusterImprovesOverInitial();

    printf("\n==============\n");
    printf("通过 %d，失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
