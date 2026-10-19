#include "eplace.h"
#include "density.h"
#include "density_grad.h"
#include "wirelength.h"
#include "dct.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

// ===========================================================================
// 任务5 阶段 #9：λ 初始化 + NAG 主循环
//
// 每个粒子（真实单元 + 虚拟 filler）维护位置 (px,py) 与 NAG 速度 (vx,vy)。
// 每轮：
//   1. 在前瞻位置 look = p + μv 处计算总梯度
//   2. v ← μv - α∇f，p ← p + v，夹回 core
//   3. 写回 Module，计算精确 HPWL 与 τ
//   4. 按 HPWL 改善率更新 λ
//
// 梯度尺度差异很大，因此 α 取「本轮最大梯度分量对应位移 = maxStep」，
// 即 α = maxStep / max|g|。这比固定学习率稳，代价是收敛可能偏慢。
// ===========================================================================

namespace PLACEMENT
{

namespace
{

inline double clampDouble(double v, double lo, double hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

double sumAbs(const vector<double> &v)
{
    double s = 0.0;
    for (size_t i = 0; i < v.size(); ++i)
        s += fabs(v[i]);
    return s;
}

/** 分位数（输入会被排序，调用方传副本）。用于诊断梯度的量级分布。 */
double percentile(vector<double> v, double p)
{
    if (v.empty()) return 0.0;
    sort(v.begin(), v.end());
    size_t idx = (size_t)(p * (double)(v.size() - 1));
    if (idx >= v.size()) idx = v.size() - 1;
    return v[idx];
}

void clampCenter(double &x, double width, const CRect &core)
{
    const double lo = (double)core.ll.x;
    const double hi = (double)core.ur.x;
    const double half = 0.5 * width;
    if (width >= hi - lo)
    {
        x = 0.5 * (lo + hi);
        return;
    }
    x = clampDouble(x, lo + half, hi - half);
}

void clampCenterY(double &y, double height, const CRect &core)
{
    const double lo = (double)core.ll.y;
    const double hi = (double)core.ur.y;
    const double half = 0.5 * height;
    if (height >= hi - lo)
    {
        y = 0.5 * (lo + hi);
        return;
    }
    y = clampDouble(y, lo + half, hi - half);
}

void syncModules(PlaceData &db,
                 const vector<double> &px,
                 const vector<double> &py)
{
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        Module *m = db.Nodes[i];
        if (!m) continue;
        m->center.x = (float)px[i];
        m->center.y = (float)py[i];
        m->coor.x   = (float)(px[i] - 0.5 * m->width);
        m->coor.y   = (float)(py[i] - 0.5 * m->height);
    }
}

} // anonymous namespace

void eplace(PlaceData &db, const EplaceOptions &opt, EplaceResult &res)
{
    res.hpwlInitial = calcTotalHPWL(db);

    // ---- 1. Bin 网格与固定密度 ----
    BinGrid grid;
    buildBinGrid(db, opt.binsX, opt.binsY, grid);
    accumulateTerminalDensity(db, grid);
    accumulateDarkDensity(db, grid);

    res.binCount        = (int)grid.binCount();
    res.terminalAreaSum = sumVector(grid.terminalArea);
    res.darkAreaSum     = sumVector(grid.darkArea);

    const int nCells = (int)db.Nodes.size();
    if (nCells == 0)
    {
        res.hpwlFinal = res.hpwlInitial;
        return;
    }

    // ---- 2. 粒子数组：前 nCells 个是真实单元，后面是 filler ----
    vector<double> px, py, pw, ph, pa;
    px.reserve(nCells);
    py.reserve(nCells);
    pw.reserve(nCells);
    ph.reserve(nCells);
    pa.reserve(nCells);

    vector<POS_2D> cellCenters(nCells);
    for (int i = 0; i < nCells; ++i)
    {
        const Module *m = db.Nodes[i];
        px.push_back((double)m->center.x);
        py.push_back((double)m->center.y);
        pw.push_back((double)m->width);
        ph.push_back((double)m->height);
        pa.push_back((double)m->area);
        cellCenters[i] = m->center;
    }

    vector<double> cellWidth(pw), cellHeight(ph);

    vector<double> nodeArea;
    accumulateParticles(cellCenters, cellWidth, cellHeight, grid, nodeArea);

    // ---- 3. Filler ----
    vector<POS_2D> fillerCenter;
    vector<double> fillerWidth, fillerHeight, fillerArea;
    initFillers(db, grid, nodeArea, opt.targetDensity, opt.seed,
                fillerCenter, fillerWidth, fillerHeight, fillerArea);

    const int nFillers = (int)fillerCenter.size();
    for (int k = 0; k < nFillers; ++k)
    {
        px.push_back((double)fillerCenter[k].x);
        py.push_back((double)fillerCenter[k].y);
        pw.push_back(fillerWidth[k]);
        ph.push_back(fillerHeight[k]);
        pa.push_back(fillerArea[k]);
    }
    const int nParticles = nCells + nFillers;

    vector<double> fillerBinArea;
    accumulateParticles(fillerCenter, fillerWidth, fillerHeight,
                        grid, fillerBinArea);

    res.fillerCount   = nFillers;
    res.particleCount = nParticles;
    res.tauInitial    = computeOverflowRatio(grid, nodeArea, fillerBinArea,
                                             opt.targetDensity);
    res.tauFinal      = res.tauInitial;

    // ---- 4. LSE 的 γ 与初始密度场 ----
    const double minBin = min(grid.binW, grid.binH);
    const double gamma  = max(1e-6, opt.gammaScale * minBin);
    res.gamma = gamma;

    Dct2D dct(grid.nx, grid.ny);
    vector<double> rho, phi, fieldX, fieldY;
    // 用「负载 - 可用容量」的有符号密度，而不是包含固定终端的总密度。
    // 原因见 density_grad.h 的说明：固定终端会主导总密度电势，导致
    // 可移动单元主要在躲终端，而不是在剩余容量里铺开。
    buildOverflowDensityField(grid, nodeArea, fillerBinArea,
                              opt.targetDensity, rho);
    solvePoisson(grid, rho, dct, phi);
    computeField(grid, phi, fieldX, fieldY);

    // ---- 5. λ 初值：线长梯度 L1 / 密度梯度 L1 ----
    vector<POS_2D> allCenters(nParticles);
    for (int i = 0; i < nParticles; ++i)
        allCenters[i] = POS_2D((float)px[i], (float)py[i]);

    vector<double> gwx, gwy, gdx, gdy;
    lseWirelengthGradient(db, cellCenters, gamma, gwx, gwy);
    computeDensityGradientExact(grid, phi, allCenters, pw, ph, gdx, gdy);

    const double numerator   = sumAbs(gwx) + sumAbs(gwy);
    const double denominator = sumAbs(gdx) + sumAbs(gdy);
    double lambda = (denominator > 0.0) ? (numerator / denominator) : 1.0;
    if (!isfinite(lambda) || lambda <= 0.0) lambda = 1.0;
    lambda = clampDouble(lambda, 1e-12, 1e12);
    if (opt.lambdaOverride > 0.0) lambda = opt.lambdaOverride;
    res.lambdaInitial = lambda;

    res.hpwlHistory.push_back(res.hpwlInitial);
    res.tauHistory.push_back(res.tauInitial);
    res.lambdaHistory.push_back(lambda);

    if (opt.trace)
    {
        cout << "bin_count: " << res.binCount << endl;
        cout << "bin_size: " << grid.binW << " x " << grid.binH << endl;
        cout << "terminal_area_sum: " << res.terminalAreaSum
             << " (fixedAreaInCore=" << db.fixedAreaInCore << ")" << endl;
        cout << "dark_area_sum: " << res.darkAreaSum << endl;
        cout << "node_area_sum: " << sumVector(nodeArea) << endl;
        cout << "filler_count: " << nFillers << endl;
        cout << "filler_area_sum: " << sumVector(fillerBinArea) << endl;
        cout << "particle_count: " << nParticles << endl;
        cout << "tau_initial: " << res.tauInitial << endl;
        cout << "gamma: " << gamma << endl;
        cout << "lambda_initial: " << lambda << endl;

        double maxAbsField = 0.0;
        for (size_t b = 0; b < fieldX.size(); ++b)
        {
            maxAbsField = max(maxAbsField, fabs(fieldX[b]));
            maxAbsField = max(maxAbsField, fabs(fieldY[b]));
        }
        cout << "rho_sum: " << sumVector(rho) << endl;
        cout << "max_abs_field: " << maxAbsField << endl;

        vector<double> wlMag, dMagCells, dMagAll;
        wlMag.reserve(nCells);
        dMagCells.reserve(nCells);
        dMagAll.reserve(nParticles);
        for (int i = 0; i < nParticles; ++i)
        {
            const double dm = max(fabs(gdx[i]), fabs(gdy[i]));
            dMagAll.push_back(dm);
            if (i < nCells)
            {
                wlMag.push_back(max(fabs(gwx[i]), fabs(gwy[i])));
                dMagCells.push_back(dm);
            }
        }
        cout << "grad_wl_l1: " << numerator
             << " grad_d_l1: " << denominator << endl;
        cout << "grad_wl_med: " << percentile(wlMag, 0.5)
             << " grad_d_cell_med: " << percentile(dMagCells, 0.5) << endl;
        cout << "grad_wl_p90: " << percentile(wlMag, 0.9)
             << " grad_d_cell_p90: " << percentile(dMagCells, 0.9) << endl;
        cout << "grad_d_all_p90: " << percentile(dMagAll, 0.9) << endl;
    }

    if (opt.maxIterations <= 0)
    {
        res.hpwlFinal  = calcTotalHPWL(db);
        res.tauFinal   = res.tauInitial;
        res.iterations = 0;
        return;
    }

    // ---- 6. NAG 主循环 ----
    vector<double> vx(nParticles, 0.0), vy(nParticles, 0.0);
    vector<double> gxTotal(nParticles, 0.0), gyTotal(nParticles, 0.0);

    // 复用缓冲区，避免每轮重新分配
    vector<POS_2D> lookAll(nParticles), lookCells(nCells), lookFillers(nFillers);
    vector<POS_2D> newAll(nParticles), newCells(nCells), newFillers(nFillers);
    vector<double> lookNode, lookFiller, newNode, newFiller;

    const double maxStep = opt.stepFraction * minBin;
    double hpwlPrev = res.hpwlInitial;
    double tauLast  = res.tauInitial;
    int    iterDone = 0;

    for (int iter = 0; iter < opt.maxIterations; ++iter)
    {
        // (1) 前瞻位置 look = p + μv
        for (int i = 0; i < nParticles; ++i)
        {
            double lx = px[i] + opt.momentum * vx[i];
            double ly = py[i] + opt.momentum * vy[i];
            clampCenter(lx, pw[i], grid.core);
            clampCenterY(ly, ph[i], grid.core);
            lookAll[i] = POS_2D((float)lx, (float)ly);
            if (i < nCells) lookCells[i] = lookAll[i];
            else            lookFillers[i - nCells] = lookAll[i];
        }

        // (2) 前瞻位置的逐 Bin 面积与密度场
        accumulateParticles(lookCells, cellWidth, cellHeight, grid, lookNode);
        accumulateParticles(lookFillers, fillerWidth, fillerHeight,
                            grid, lookFiller);
        buildOverflowDensityField(grid, lookNode, lookFiller,
                                  opt.targetDensity, rho);
        solvePoisson(grid, rho, dct, phi);
        computeDensityGradientExact(grid, phi, lookAll, pw, ph, gdx, gdy);

        // (3) 线长梯度
        lseWirelengthGradient(db, lookCells, gamma, gwx, gwy);

        // (4) 总梯度与自适应步长
        //
        // 密度梯度是重尾分布：少数位于终端边缘的粒子梯度极大，
        // 若用全局 max 归一化，典型单元的步长会被压到 0.1 以下，500 轮也走不动。
        // 这里对梯度做 p90 幅值裁剪，再按裁剪后的幅值定步长：
        //   90% 的粒子按原方向拿到接近 maxStep 的位移，极端粒子被限幅。
        double gmax = 0.0;
        vector<double> gMag(nParticles, 0.0);
        for (int i = 0; i < nParticles; ++i)
        {
            const double gx = (i < nCells) ? (gwx[i] + lambda * gdx[i])
                                           : (lambda * gdx[i]);
            const double gy = (i < nCells) ? (gwy[i] + lambda * gdy[i])
                                           : (lambda * gdy[i]);
            gxTotal[i] = gx;
            gyTotal[i] = gy;
            const double mag = sqrt(gx * gx + gy * gy);
            gMag[i] = mag;
            if (mag > gmax) gmax = mag;
        }
        if (!(gmax > 0.0) || !isfinite(gmax)) break;

        const double clipMag = max(1e-12, percentile(gMag, 0.9));
        const double alpha   = maxStep / clipMag;

        // (5) NAG 更新 + 夹回 core
        for (int i = 0; i < nParticles; ++i)
        {
            double gx = gxTotal[i];
            double gy = gyTotal[i];
            if (gMag[i] > clipMag)
            {
                const double scale = clipMag / gMag[i];
                gx *= scale;
                gy *= scale;
            }

            vx[i] = opt.momentum * vx[i] - alpha * gx;
            vy[i] = opt.momentum * vy[i] - alpha * gy;

            // 限制单轮位移，防止动量在边界附近来回弹
            const double vm = sqrt(vx[i] * vx[i] + vy[i] * vy[i]);
            if (vm > maxStep)
            {
                const double scale = maxStep / vm;
                vx[i] *= scale;
                vy[i] *= scale;
            }

            px[i] += vx[i];
            py[i] += vy[i];
            clampCenter(px[i], pw[i], grid.core);
            clampCenterY(py[i], ph[i], grid.core);
        }
        syncModules(db, px, py);

        // (6) 精确 HPWL 与 τ（用更新后的位置重算面积）
        const double hpwl = calcTotalHPWL(db);

        for (int i = 0; i < nParticles; ++i)
        {
            newAll[i] = POS_2D((float)px[i], (float)py[i]);
            if (i < nCells) newCells[i] = newAll[i];
            else            newFillers[i - nCells] = newAll[i];
        }
        accumulateParticles(newCells, cellWidth, cellHeight, grid, newNode);
        accumulateParticles(newFillers, fillerWidth, fillerHeight,
                            grid, newFiller);
        const double tau = computeOverflowRatio(grid, newNode, newFiller,
                                                opt.targetDensity);

        // (7) λ 动态更新：
        //     改善大 → μ≈1.0（保持 λ，先优化线长）
        //     没改善 → μ>1.1（加大密度权重）
        //     变差   → 最多 1.5 倍
        double muLambda = 1.0;
        if (opt.lambdaOverride <= 0.0 && hpwlPrev > 1.0)
        {
            const double rel = (hpwlPrev - hpwl) / hpwlPrev;
            if (rel < -0.005)
            {
                // HPWL 明显变差：密度权重可能过大，退一步
                muLambda = 0.8;
            }
            else if (fabs(rel) < 0.001 && tau > opt.tauMin)
            {
                // HPWL 基本不动且密度仍超标：小幅加大密度权重
                muLambda = 1.1;
            }
            else if (rel > 0.002)
            {
                // 线长在改善：保持权重，先把线长做好
                muLambda = 1.0;
            }
            else
            {
                muLambda = 1.02;
            }
        }
        lambda = clampDouble(lambda * muLambda, 1e-12, 1e12);

        res.hpwlHistory.push_back(hpwl);
        res.tauHistory.push_back(tau);
        res.lambdaHistory.push_back(lambda);

        if (opt.trace)
        {
            // 只统计可移动单元（不含 filler）的溢出率，用于区分是
            // 「filler 没铺开」还是「真实单元没铺开」。
            const double binArea = grid.binArea();
            double overflowCells = 0.0, denomCells = 0.0;
            for (size_t b = 0; b < grid.binCount(); ++b)
            {
                double cap = opt.targetDensity * binArea
                           - grid.terminalArea[b] - grid.darkArea[b];
                if (cap < 0.0) cap = 0.0;
                if (newNode[b] > cap) overflowCells += newNode[b] - cap;
                denomCells += newNode[b];
            }
            const double tauCells = (denomCells > 0.0)
                                  ? (overflowCells / denomCells) : 0.0;

            cout << "iter " << (iter + 1)
                 << " hpwl " << (long long)hpwl
                 << " tau " << tau
                 << " tau_cells " << tauCells
                 << " lambda " << lambda
                 << " gmax " << gmax
                 << " clip " << clipMag
                 << " D " << densityEnergy(grid, rho, phi) << endl;
        }

        hpwlPrev = hpwl;
        tauLast  = tau;
        iterDone = iter + 1;

        if (!isfinite(hpwl)) break;
        if (tau <= opt.tauMin) break;
    }

    res.iterations = iterDone;
    res.hpwlFinal  = calcTotalHPWL(db);
    res.tauFinal   = tauLast;
}

} // namespace PLACEMENT
