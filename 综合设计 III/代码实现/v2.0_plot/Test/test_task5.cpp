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
#include "../MyPlace/myplace.h"
#include "../MyPlace/eplace.h"
#include "../MyPlace/density.h"
#include "../MyPlace/dct.h"
#include "../MyPlace/density_grad.h"
#include "../MyPlace/wirelength.h"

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

// ---------------------------------------------------------------------------
// #4 Bin 网格与固定密度：用 2×2 网格手算，避免依赖外部数据文件。
// ---------------------------------------------------------------------------
void testBinGrid()
{
    printf("\n== Bin 网格 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(2.0f, 2.0f);

    PLACEMENT::BinGrid grid;
    PLACEMENT::buildBinGrid(db, 2, 2, grid);

    check(grid.nx == 2 && grid.ny == 2, "2×2 网格维度");
    checkNear(grid.binW, 1.0, 1e-12, "binW = 1");
    checkNear(grid.binH, 1.0, 1e-12, "binH = 1");
    checkNear(grid.binArea(), 1.0, 1e-12, "binArea = 1");
    check(grid.binCount() == 4, "binCount = 4");

    vector<double> out(grid.binCount(), 0.0);

    // 跨四个 Bin 中心的正方形：每个 Bin 分到 0.25
    PLACEMENT::accumulateRect(grid, 0.5, 0.5, 1.5, 1.5, out);
    for (int i = 0; i < 4; ++i)
        checkNear(out[i], 0.25, 1e-12, "跨四个 Bin 的矩形：每格 0.25");

    // 正好压在 Bin 边界上：只应进入 (0,0) 这一个 Bin
    fill(out.begin(), out.end(), 0.0);
    PLACEMENT::accumulateRect(grid, 0.0, 0.0, 1.0, 1.0, out);
    checkNear(out[grid.index(0, 0)], 1.0, 1e-12, "边界对齐：只算 (0,0)");
    checkNear(out[grid.index(1, 0)], 0.0, 1e-12, "边界对齐：不重复算 (1,0)");
    checkNear(out[grid.index(0, 1)], 0.0, 1e-12, "边界对齐：不重复算 (0,1)");
    checkNear(out[grid.index(1, 1)], 0.0, 1e-12, "边界对齐：不重复算 (1,1)");

    // 完全在 core 外
    fill(out.begin(), out.end(), 0.0);
    PLACEMENT::accumulateRect(grid, -1.0, -1.0, -0.5, -0.5, out);
    checkNear(PLACEMENT::sumVector(out), 0.0, 1e-12, "core 外矩形不计入");

    // 整个 core：总面积 = 4
    fill(out.begin(), out.end(), 0.0);
    PLACEMENT::accumulateRect(grid, 0.0, 0.0, 2.0, 2.0, out);
    checkNear(PLACEMENT::sumVector(out), 4.0, 1e-12, "整个 core 的面积为 4");
    for (int i = 0; i < 4; ++i)
        checkNear(out[i], 1.0, 1e-12, "整 core 时每个 Bin 面积 = 1");
}

void testTerminalAndDark()
{
    printf("\n== 终端 / dark 密度 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(2.0f, 2.0f);

    Module *term = new Module(0, "t", 1.0f, 1.0f);
    term->coor = POS_2D(0.5f, 0.5f);
    term->isFixed = true;
    db.Terminals.push_back(term);

    SiteRow row;
    row.start  = POS_2D(0.0f, 0.0f);
    row.end    = POS_2D(2.0f, 0.0f);
    row.bottom = 0.0;
    row.height = 1.0;
    db.SiteRows.push_back(row);

    PLACEMENT::BinGrid grid;
    PLACEMENT::buildBinGrid(db, 2, 2, grid);
    PLACEMENT::accumulateTerminalDensity(db, grid);
    PLACEMENT::accumulateDarkDensity(db, grid);

    checkNear(PLACEMENT::sumVector(grid.terminalArea), 1.0, 1e-12,
              "终端总面积 = 1");
    // 终端 (0.5,0.5)~(1.5,1.5) 跨四个 Bin，每个分到 0.25
    for (int iy = 0; iy < 2; ++iy)
        for (int ix = 0; ix < 2; ++ix)
            checkNear(grid.terminalArea[grid.index(ix, iy)], 0.25, 1e-12,
                      "跨四个 Bin 的终端：每格 0.25");
    checkNear(PLACEMENT::sumVector(grid.darkArea), 2.0, 1e-12,
              "dark 总面积 = core 4 - row 2");
    checkNear(grid.darkArea[grid.index(0, 0)], 0.0, 1e-12,
              "下半行可放置：dark = 0");
    checkNear(grid.darkArea[grid.index(0, 1)], 1.0, 1e-12,
              "上半行不可放置：dark = 1");
    checkNear(grid.darkArea[grid.index(1, 1)], 1.0, 1e-12,
              "上半行右侧不可放置：dark = 1");

    delete term;
}

// ---------------------------------------------------------------------------
// #5 Filler 初始化与 τ
// ---------------------------------------------------------------------------
void testFillersAndTau()
{
    printf("\n== Filler / τ ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(2.0f, 2.0f);
    db.movableArea   = 2.0;      // 两个 1×1 可移动单元
    db.fixedAreaInCore = 0.0;

    Module *a = new Module(0, "a", 1.0f, 1.0f);
    a->coor   = POS_2D(0.0f, 0.0f);
    a->center = POS_2D(0.5f, 0.5f);
    Module *b = new Module(1, "b", 1.0f, 1.0f);
    b->coor   = POS_2D(1.0f, 1.0f);
    b->center = POS_2D(1.5f, 1.5f);
    db.Nodes.push_back(a);
    db.Nodes.push_back(b);

    PLACEMENT::BinGrid grid;
    PLACEMENT::buildBinGrid(db, 2, 2, grid);

    vector<POS_2D> centers;
    vector<double> widths, heights;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        centers.push_back(db.Nodes[i]->center);
        widths.push_back(db.Nodes[i]->width);
        heights.push_back(db.Nodes[i]->height);
    }

    vector<double> nodeArea;
    PLACEMENT::accumulateParticles(centers, widths, heights, grid, nodeArea);
    checkNear(PLACEMENT::sumVector(nodeArea), 2.0, 1e-12,
              "可移动单元面积和 = 2");

    // target 0.9：总容量 3.6，已有 2，需要 filler 1.6
    vector<POS_2D> fc;
    vector<double> fw, fh, fa;
    PLACEMENT::initFillers(db, grid, nodeArea, 0.9, 123u, fc, fw, fh, fa);

    check(fc.size() == 2, "filler 数量 = 2");
    checkNear(PLACEMENT::sumVector(fa), 1.6, 1e-9, "filler 总面积 = 1.6");
    check(fc.size() == fw.size() && fc.size() == fh.size(), "filler 数组长度一致");
    check(db.Nodes.size() == 2, "filler 不写回 PlaceData::Nodes");

    bool inside = true;
    for (size_t i = 0; i < fc.size(); ++i)
    {
        if (fc[i].x - 0.5 * fw[i] < -1e-9 ||
            fc[i].x + 0.5 * fw[i] > 2.0 + 1e-9 ||
            fc[i].y - 0.5 * fh[i] < -1e-9 ||
            fc[i].y + 0.5 * fh[i] > 2.0 + 1e-9)
            inside = false;
    }
    check(inside, "所有 filler 都在 core 内");

    // τ 手算：binArea=1、target=0.8、无终端/dark
    // nodeArea = {0.5,0.5,0.5,0.5}, fillerArea = {0.5,0,0.5,0}
    // capacity = 0.8；overflow = 0.2 + 0 + 0.2 + 0 = 0.4；denom = 3
    vector<double> nA(4, 0.5), fA(4, 0.0);
    fA[0] = 0.5;
    fA[2] = 0.5;
    checkNear(PLACEMENT::computeOverflowRatio(grid, nA, fA, 0.8),
              0.4 / 3.0, 1e-12, "τ = 0.4 / 3");

    // 把 (0,0) 的容量用固定终端占满：该 Bin 的 load 全部溢出
    // overflow = 1.0 + 0 + 0.2 + 0 = 1.2；denom 仍为 3
    grid.terminalArea[grid.index(0, 0)] = 0.8;
    checkNear(PLACEMENT::computeOverflowRatio(grid, nA, fA, 0.8),
              1.2 / 3.0, 1e-12, "终端占用后 τ = 1.2 / 3");

    // 终端面积超过 target*binArea 时，capacity 必须夹到 0，
    // 不能把负容量当成额外 overflow（否则 τ 可能 > 1）。
    grid.terminalArea[grid.index(0, 0)] = 1.5;
    checkNear(PLACEMENT::computeOverflowRatio(grid, nA, fA, 0.8),
              1.2 / 3.0, 1e-12, "负容量夹到 0，τ 仍为 1.2 / 3");

    delete a;
    delete b;
}

// ---------------------------------------------------------------------------
// #6 DCT：正逆变换 + 直接 O(N²) 逐项公式
// ---------------------------------------------------------------------------
void testDct()
{
    printf("\n== DCT ==\n");

    const double pi = acos(-1.0);

    // ---- 4×4：与逐项公式逐系数比对 ----
    {
        const int nx = 4, ny = 4;
        PLACEMENT::Dct2D dct(nx, ny);

        vector<double> x((size_t)nx * ny);
        for (int iy = 0; iy < ny; ++iy)
            for (int ix = 0; ix < nx; ++ix)
                x[(size_t)iy * nx + ix] = 0.37 * (ix + 1) - 0.21 * (iy + 2) + 0.05 * ix * iy;

        vector<double> y(x.size()), z(x.size());
        dct.forward(x, y);
        dct.inverse(y, z);

        double maxRoundTrip = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
            maxRoundTrip = max(maxRoundTrip, fabs(z[i] - x[i]));
        checkNear(maxRoundTrip, 0.0, 1e-10, "4×4 正逆变换还原");

        double maxDirect = 0.0;
        for (int ky = 0; ky < ny; ++ky)
        {
            for (int kx = 0; kx < nx; ++kx)
            {
                double ref = 0.0;
                for (int iy = 0; iy < ny; ++iy)
                    for (int ix = 0; ix < nx; ++ix)
                        ref += x[(size_t)iy * nx + ix]
                             * cos(pi * (ix + 0.5) * kx / nx)
                             * cos(pi * (iy + 0.5) * ky / ny);
                ref *= 4.0;   // 两个维度各贡献因子 2

                maxDirect = max(maxDirect,
                                fabs(y[(size_t)ky * nx + kx] - ref));
            }
        }
        checkNear(maxDirect, 0.0, 1e-9, "4×4 DCT 与逐项公式一致");
    }

    // ---- 非方阵：8×5 正逆变换 ----
    {
        const int nx = 8, ny = 5;
        PLACEMENT::Dct2D dct(nx, ny);
        vector<double> x((size_t)nx * ny);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = sin(0.1 * (double)i) + 0.3 * cos(0.07 * (double)i);

        vector<double> y(x.size()), z(x.size());
        dct.forward(x, y);
        dct.inverse(y, z);

        double maxErr = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
            maxErr = max(maxErr, fabs(z[i] - x[i]));
        checkNear(maxErr, 0.0, 1e-10, "8×5 正逆变换还原");
    }
}

// ---------------------------------------------------------------------------
// #7 密度场 / 泊松电势 / 电场
// ---------------------------------------------------------------------------
void testDensityField()
{
    printf("\n== 密度场 / 电势 / 电场 ==\n");

    const int nx = 8, ny = 8;
    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D((float)nx, (float)ny);

    PLACEMENT::BinGrid grid;
    PLACEMENT::buildBinGrid(db, nx, ny, grid);
    PLACEMENT::Dct2D dct(nx, ny);

    vector<double> nodeArea(grid.binCount(), 0.0);
    vector<double> fillerArea(grid.binCount(), 0.0);
    vector<double> rho, phi, fx, fy;

    // ---- 均匀密度：扣除均值后电势/电场应为 0 ----
    fill(nodeArea.begin(), nodeArea.end(), 1.0);
    PLACEMENT::buildDensityField(grid, nodeArea, fillerArea, rho);
    PLACEMENT::solvePoisson(grid, rho, dct, phi);
    PLACEMENT::computeField(grid, phi, fx, fy);

    double maxField = 0.0;
    for (size_t i = 0; i < fx.size(); ++i)
        maxField = max(maxField, max(fabs(fx[i]), fabs(fy[i])));
    checkNear(maxField, 0.0, 1e-9, "均匀密度：电场为 0");

    // ---- 非均匀密度：验证离散泊松方程 -∇²φ = ρ - mean(ρ) ----
    for (int i = 0; i < (int)nodeArea.size(); ++i)
        nodeArea[i] = 1.0 + 0.3 * sin(0.4 * (double)i);

    PLACEMENT::buildDensityField(grid, nodeArea, fillerArea, rho);
    PLACEMENT::solvePoisson(grid, rho, dct, phi);

    double meanRho = PLACEMENT::sumVector(rho) / (double)rho.size();
    double maxLapErr = 0.0;
    for (int iy = 0; iy < ny; ++iy)
    {
        for (int ix = 0; ix < nx; ++ix)
        {
            const int idx = grid.index(ix, iy);
            const int xl = (ix == 0) ? ix : ix - 1;            // 镜像 Neumann
            const int xr = (ix == nx - 1) ? ix : ix + 1;
            const int yl = (iy == 0) ? iy : iy - 1;
            const int yr = (iy == ny - 1) ? iy : iy + 1;

            const double lap =
                (phi[grid.index(xr, iy)] - 2.0 * phi[idx] + phi[grid.index(xl, iy)])
                    / (grid.binW * grid.binW)
              + (phi[grid.index(ix, yr)] - 2.0 * phi[idx] + phi[grid.index(ix, yl)])
                    / (grid.binH * grid.binH);

            maxLapErr = max(maxLapErr, fabs(lap + (rho[idx] - meanRho)));
        }
    }
    checkNear(maxLapErr, 0.0, 1e-8, "-∇²φ = ρ - mean(ρ)");

    // ---- 两个正电荷：梯度方向必须把它们推开 ----
    // 两个 1×1 电荷分别正好落在一个 Bin 内
    vector<POS_2D> centers(2);
    centers[0] = POS_2D(2.5f, 3.5f);
    centers[1] = POS_2D(5.5f, 3.5f);
    vector<double> widths(2, 1.0), heights(2, 1.0), areas(2, 1.0);

    PLACEMENT::accumulateParticles(centers, widths, heights, grid, nodeArea);
    fill(fillerArea.begin(), fillerArea.end(), 0.0);
    PLACEMENT::buildDensityField(grid, nodeArea, fillerArea, rho);
    PLACEMENT::solvePoisson(grid, rho, dct, phi);
    PLACEMENT::computeField(grid, phi, fx, fy);

    const double leftFx  = PLACEMENT::sampleBilinear(grid, fx, 2.5, 3.5);
    const double rightFx = PLACEMENT::sampleBilinear(grid, fx, 5.5, 3.5);
    check(leftFx > 0.0,  "左电荷处 ∇φ 指向右（梯度下降会向左推开）");
    check(rightFx < 0.0, "右电荷处 ∇φ 指向左（梯度下降会向右推开）");

    vector<double> gx, gy;
    PLACEMENT::computeDensityGradient(grid, fx, fy, centers, areas, gx, gy);
    check(gx[0] > 0.0 && gx[1] < 0.0, "密度梯度把两个正电荷推开");

    // ---- 能量梯度的有限差分检查 ----
    // 把左侧电荷放在 Bin 边界上，移动它会线性改变两个 Bin 的面积分配，
    // 这样 D(x) 在 eps 尺度内是光滑的、有限的差分才有意义。
    vector<POS_2D> fdCenters(2);
    fdCenters[0] = POS_2D(2.0f, 3.5f);
    fdCenters[1] = POS_2D(5.5f, 3.5f);

    vector<double> fdWidths(2, 1.0), fdHeights(2, 1.0), fdAreas(2, 1.0);
    vector<double> naBase;
    PLACEMENT::accumulateParticles(fdCenters, fdWidths, fdHeights, grid, naBase);
    fill(fillerArea.begin(), fillerArea.end(), 0.0);

    vector<double> rhoBase, phiBase, fieldXBase, fieldYBase;
    PLACEMENT::buildDensityField(grid, naBase, fillerArea, rhoBase);
    PLACEMENT::solvePoisson(grid, rhoBase, dct, phiBase);
    PLACEMENT::computeField(grid, phiBase, fieldXBase, fieldYBase);
    vector<double> gxBase, gyBase;
    // 用离散能量的精确梯度做对照；场插值版本只用于物理方向检查。
    PLACEMENT::computeDensityGradientExact(grid, phiBase, fdCenters,
                                           fdWidths, fdHeights, gxBase, gyBase);

    const double eps = 1e-3;
    const double energyPlus = [&]() {
        vector<POS_2D> c = fdCenters;
        c[0].x = (float)(fdCenters[0].x + eps);
        vector<double> na, r, p;
        PLACEMENT::accumulateParticles(c, fdWidths, fdHeights, grid, na);
        PLACEMENT::buildDensityField(grid, na, fillerArea, r);
        PLACEMENT::solvePoisson(grid, r, dct, p);
        return PLACEMENT::densityEnergy(grid, r, p);
    }();
    const double energyMinus = [&]() {
        vector<POS_2D> c = fdCenters;
        c[0].x = (float)(fdCenters[0].x - eps);
        vector<double> na, r, p;
        PLACEMENT::accumulateParticles(c, fdWidths, fdHeights, grid, na);
        PLACEMENT::buildDensityField(grid, na, fillerArea, r);
        PLACEMENT::solvePoisson(grid, r, dct, p);
        return PLACEMENT::densityEnergy(grid, r, p);
    }();

    const double fdGrad = (energyPlus - energyMinus) / (2.0 * eps);
    const double tolerance = 0.05 * fabs(gxBase[0]) + 1e-9;
    checkNear(fdGrad, gxBase[0], tolerance,
              "密度能量梯度与有限差分一致（相对误差 < 5%）");
}

// ---------------------------------------------------------------------------
// #8 LSE 平滑线长与梯度
// ---------------------------------------------------------------------------
void testLseWirelength()
{
    printf("\n== LSE 线长 ==\n");

    PlaceData db;
    db.moduleCount = 3;

    Module *a = new Module(0, "a", 1.0f, 1.0f);
    Module *b = new Module(1, "b", 1.0f, 1.0f);
    Module *c = new Module(2, "c", 1.0f, 1.0f);
    a->center = POS_2D(0.0f, 0.0f);
    b->center = POS_2D(4.0f, 1.0f);
    c->center = POS_2D(10.0f, 2.0f);
    db.Nodes.push_back(a);
    db.Nodes.push_back(b);
    db.Nodes.push_back(c);

    Net *net = new Net();
    Pin *pa = new Pin(); pa->module = a; pa->net = net; pa->offset = POS_2D(0.0f, 0.0f);
    Pin *pb = new Pin(); pb->module = b; pb->net = net; pb->offset = POS_2D(0.0f, 0.0f);
    Pin *pc = new Pin(); pc->module = c; pc->net = net; pc->offset = POS_2D(0.0f, 0.0f);
    net->netPins.push_back(pa);
    net->netPins.push_back(pb);
    net->netPins.push_back(pc);
    db.Nets.push_back(net);

    // γ 很小时 LSE 应逼近精确 HPWL：x 跨度 10，y 跨度 2 => 12
    // 注意：y 取 0/1/2，避免并列最小值带来的 γ·ln(k) 偏置。
    checkNear(PLACEMENT::lseNetHPWL(net, 1e-3), 12.0, 1e-5,
              "γ=1e-3 时 LSE ≈ 精确 HPWL");

    const double gamma = 0.5;
    vector<POS_2D> centers;
    centers.push_back(a->center);
    centers.push_back(b->center);
    centers.push_back(c->center);

    vector<double> gx, gy;
    PLACEMENT::lseWirelengthGradient(db, centers, gamma, gx, gy);

    // 有限差分逐个模块验证解析梯度
    // 位置存成 float（ULP 在 10 附近约 1e-6），eps 太小会让差分被舍入误差污染；
    // 取 1e-2 后，截断误差 ~eps²/γ² 与舍入误差都在 1e-4 量级。
    const double eps = 1e-2;
    double maxErr = 0.0;

    for (int i = 0; i < 3; ++i)
    {
        // x 方向
        Module *m = db.Nodes[i];
        const double oldX = m->center.x;
        centers[i].x = (float)(oldX + eps);
        m->center.x = (float)(oldX + eps);
        const double plusX = PLACEMENT::lseTotalHPWL(db, gamma);
        centers[i].x = (float)(oldX - eps);
        m->center.x = (float)(oldX - eps);
        const double minusX = PLACEMENT::lseTotalHPWL(db, gamma);
        m->center.x = (float)oldX;
        centers[i].x = (float)oldX;

        const double fdX = (plusX - minusX) / (2.0 * eps);
        maxErr = max(maxErr, fabs(fdX - gx[i]));

        // y 方向
        const double oldY = m->center.y;
        centers[i].y = (float)(oldY + eps);
        m->center.y = (float)(oldY + eps);
        const double plusY = PLACEMENT::lseTotalHPWL(db, gamma);
        centers[i].y = (float)(oldY - eps);
        m->center.y = (float)(oldY - eps);
        const double minusY = PLACEMENT::lseTotalHPWL(db, gamma);
        m->center.y = (float)oldY;
        centers[i].y = (float)oldY;

        const double fdY = (plusY - minusY) / (2.0 * eps);
        maxErr = max(maxErr, fabs(fdY - gy[i]));
    }

    checkNear(maxErr, 0.0, 1e-3, "LSE 梯度与有限差分一致");

    delete pa; delete pb; delete pc;
    delete net;
    delete a; delete b; delete c;
}

// ---------------------------------------------------------------------------
// #9 NAG 主循环：小规模端到端冒烟测试
// ---------------------------------------------------------------------------
void testNesterovSmoke()
{
    printf("\n== NAG 主循环 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(20.0f, 20.0f);
    db.moduleCount   = 4;
    db.movableArea   = 16.0;     // 4 个 2×2 单元
    db.fixedAreaInCore = 0.0;

    Net *net = new Net();
    for (int i = 0; i < 4; ++i)
    {
        Module *m = new Module(i, "m", 2.0f, 2.0f);
        // 四个单元初始叠在中心附近，密度项应把它们推开
        m->center = POS_2D(9.0f + 0.5f * i, 10.0f);
        m->coor   = POS_2D(m->center.x - 1.0f, m->center.y - 1.0f);
        db.Nodes.push_back(m);

        Pin *p = new Pin();
        p->module = m;
        p->net = net;
        p->offset = POS_2D(0.0f, 0.0f);
        net->netPins.push_back(p);
    }
    db.Nets.push_back(net);

    PLACEMENT::EplaceOptions opt;
    opt.binsX = opt.binsY = 8;
    opt.targetDensity = 0.5;
    opt.maxIterations = 10;
    opt.stepFraction  = 0.5;
    opt.trace = false;

    PLACEMENT::EplaceResult res;
    PLACEMENT::eplace(db, opt, res);

    check(res.iterations > 0, "NAG 至少执行了一轮");
    check(isfinite(res.hpwlFinal), "最终 HPWL 有限");
    check(isfinite(res.tauFinal), "最终 τ 有限");

    bool inside = true;
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (m->coor.x < -1e-4 || m->coor.y < -1e-4 ||
            m->coor.x + m->width > 20.0 + 1e-4 ||
            m->coor.y + m->height > 20.0 + 1e-4)
            inside = false;
    }
    check(inside, "NAG 更新后所有单元仍在 core 内");

    for (size_t i = 0; i < net->netPins.size(); ++i) delete net->netPins[i];
    delete net;
    for (size_t i = 0; i < db.Nodes.size(); ++i) delete db.Nodes[i];
}

// ---------------------------------------------------------------------------
// #3 骨架：eplace() 必须是一次无害空跑。
// 用两个单元、一个 2-pin 网络构造最小 PlaceData（HPWL = 50）。
// ---------------------------------------------------------------------------
void testEplaceSkeleton()
{
    printf("\n== ePlace 骨架 ==\n");

    PlaceData db;
    db.chipRegion.ll = POS_2D(0.0f, 0.0f);
    db.chipRegion.ur = POS_2D(100.0f, 100.0f);

    Module *a = new Module(0, "a", 10.0f, 10.0f);
    a->coor   = POS_2D(10.0f, 10.0f);
    a->center = POS_2D(15.0f, 15.0f);
    Module *b = new Module(1, "b", 10.0f, 10.0f);
    b->coor   = POS_2D(60.0f, 10.0f);
    b->center = POS_2D(65.0f, 15.0f);
    db.Nodes.push_back(a);
    db.Nodes.push_back(b);

    Net *net = new Net();
    Pin *p1 = new Pin();
    Pin *p2 = new Pin();
    p1->module = a; p1->net = net; p1->offset = POS_2D(0.0f, 0.0f);
    p2->module = b; p2->net = net; p2->offset = POS_2D(0.0f, 0.0f);
    net->netPins.push_back(p1);
    net->netPins.push_back(p2);
    db.Nets.push_back(net);

    const double before = PLACEMENT::calcTotalHPWL(db);
    const POS_2D aBefore = a->coor;
    const POS_2D bBefore = b->coor;

    db.movableArea = 200.0;      // 两个 10×10 单元
    db.moduleCount = 2;

    PLACEMENT::EplaceOptions opt;
    opt.maxIterations = 0;       // 骨架检查只验证初始化路径
    opt.binsX = opt.binsY = 8;
    PLACEMENT::EplaceResult  res;
    PLACEMENT::eplace(db, opt, res);

    checkNear(before, 50.0, 1e-9, "构造的最小布局 HPWL = 50");
    checkNear(res.hpwlInitial, before, 1e-9, "骨架记录 hpwlInitial");
    checkNear(res.hpwlFinal, before, 1e-9, "骨架不改变 HPWL");
    check(res.iterations == 0, "骨架阶段 iterations = 0");
    check(a->coor.x == aBefore.x && a->coor.y == aBefore.y, "骨架不移动单元 a");
    check(b->coor.x == bBefore.x && b->coor.y == bBefore.y, "骨架不移动单元 b");

    delete p1;
    delete p2;
    delete net;
    delete a;
    delete b;
}

} // anonymous namespace

int main()
{
    printf("任务5 单元测试\n");
    printf("==============\n");

    testBasicTypes();
    testBinGrid();
    testTerminalAndDark();
    testFillersAndTau();
    testDct();
    testDensityField();
    testLseWirelength();
    testNesterovSmoke();
    testEplaceSkeleton();

    printf("\n==============\n");
    printf("通过 %d，失败 %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
