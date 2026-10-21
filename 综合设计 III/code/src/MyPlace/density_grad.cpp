#include "density_grad.h"

#include <cassert>
#include <cmath>

// ===========================================================================
// 任务5 阶段 #7：ePlace 静电密度模型
//
// 离散化约定（与 dct.h 一致，index = iy*nx + ix）：
//   - 未知量 φ 定义在 Bin 中心；
//   - 5 点 Laplacian，Neumann 边界（镜像 ghost cell）；
//   - DCT-II 对角化后，特征值
//       λ = (2-2cos(π kx/nx))/binW² + (2-2cos(π ky/ny))/binH²
//   - 零频分量置 0，因此解满足 -∇²φ = ρ - mean(ρ)。
// ===========================================================================

namespace PLACEMENT
{

namespace
{
inline double piValue()
{
    return acos(-1.0);
}
} // anonymous namespace

void buildDensityField(const BinGrid &grid,
                       const vector<double> &nodeArea,
                       const vector<double> &fillerArea,
                       vector<double> &rho)
{
    const size_t n = grid.binCount();
    assert(nodeArea.size() == n && fillerArea.size() == n);

    rho.assign(n, 0.0);
    const double binArea = grid.binArea();
    for (size_t b = 0; b < n; ++b)
    {
        rho[b] = (nodeArea[b] + fillerArea[b]
                  + grid.terminalArea[b] + grid.darkArea[b]) / binArea;
    }
}

void buildOverflowDensityField(const BinGrid &grid,
                               const vector<double> &nodeArea,
                               const vector<double> &fillerArea,
                               double targetDensity,
                               vector<double> &rho)
{
    const size_t n = grid.binCount();
    assert(nodeArea.size() == n && fillerArea.size() == n);

    rho.assign(n, 0.0);
    const double binArea = grid.binArea();
    for (size_t b = 0; b < n; ++b)
    {
        double capacity = targetDensity * binArea
                        - grid.terminalArea[b]
                        - grid.darkArea[b];
        if (capacity < 0.0) capacity = 0.0;
        rho[b] = (nodeArea[b] + fillerArea[b] - capacity) / binArea;
    }
}

void solvePoisson(const BinGrid &grid,
                  const vector<double> &rho,
                  Dct2D &dct,
                  vector<double> &phi)
{
    const size_t n = grid.binCount();
    assert(rho.size() == n);
    assert(dct.nx() == grid.nx && dct.ny() == grid.ny);

    vector<double> rhoHat(n), phiHat(n, 0.0);
    dct.forward(rho, rhoHat);

    // 调用方可能传入空 vector；Dct2D 的契约是 out.size() == size()。
    phi.assign(n, 0.0);

    const double pi = piValue();
    const double invW2 = 1.0 / (grid.binW * grid.binW);
    const double invH2 = 1.0 / (grid.binH * grid.binH);

    for (int iy = 0; iy < grid.ny; ++iy)
    {
        const double ly = (2.0 - 2.0 * cos(pi * (double)iy / (double)grid.ny)) * invH2;
        for (int ix = 0; ix < grid.nx; ++ix)
        {
            const int idx = grid.index(ix, iy);
            if (ix == 0 && iy == 0)
            {
                phiHat[idx] = 0.0;      // Neumann 问题：零频不可解，置零
                continue;
            }
            const double lx = (2.0 - 2.0 * cos(pi * (double)ix / (double)grid.nx)) * invW2;
            const double lambda = lx + ly;
            phiHat[idx] = (lambda > 0.0) ? (rhoHat[idx] / lambda) : 0.0;
        }
    }

    dct.inverse(phiHat, phi);
}

void computeField(const BinGrid &grid,
                  const vector<double> &phi,
                  vector<double> &fieldX,
                  vector<double> &fieldY)
{
    assert(phi.size() == grid.binCount());

    fieldX.assign(grid.binCount(), 0.0);
    fieldY.assign(grid.binCount(), 0.0);

    for (int iy = 0; iy < grid.ny; ++iy)
    {
        for (int ix = 0; ix < grid.nx; ++ix)
        {
            const int idx = grid.index(ix, iy);

            double dx;
            if (grid.nx == 1)      dx = 0.0;
            else if (ix == 0)      dx = (phi[grid.index(ix + 1, iy)] - phi[idx]) / grid.binW;
            else if (ix == grid.nx - 1)
                dx = (phi[idx] - phi[grid.index(ix - 1, iy)]) / grid.binW;
            else
                dx = (phi[grid.index(ix + 1, iy)] - phi[grid.index(ix - 1, iy)])
                   / (2.0 * grid.binW);

            double dy;
            if (grid.ny == 1)      dy = 0.0;
            else if (iy == 0)      dy = (phi[grid.index(ix, iy + 1)] - phi[idx]) / grid.binH;
            else if (iy == grid.ny - 1)
                dy = (phi[idx] - phi[grid.index(ix, iy - 1)]) / grid.binH;
            else
                dy = (phi[grid.index(ix, iy + 1)] - phi[grid.index(ix, iy - 1)])
                   / (2.0 * grid.binH);

            fieldX[idx] = dx;
            fieldY[idx] = dy;
        }
    }
}

double sampleBilinear(const BinGrid &grid,
                      const vector<double> &field,
                      double x, double y)
{
    assert(field.size() == grid.binCount());
    if (grid.nx <= 0 || grid.ny <= 0) return 0.0;

    // Bin 中心在 ll + (i+0.5)*bin，所以连续坐标先减 0.5
    double u = (x - (double)grid.core.ll.x) / grid.binW - 0.5;
    double v = (y - (double)grid.core.ll.y) / grid.binH - 0.5;

    if (u < 0.0) u = 0.0;
    if (v < 0.0) v = 0.0;
    if (u > (double)(grid.nx - 1)) u = (double)(grid.nx - 1);
    if (v > (double)(grid.ny - 1)) v = (double)(grid.ny - 1);

    const int ix0 = (int)floor(u);
    const int iy0 = (int)floor(v);
    const int ix1 = min(ix0 + 1, grid.nx - 1);
    const int iy1 = min(iy0 + 1, grid.ny - 1);
    const double tx = u - (double)ix0;
    const double ty = v - (double)iy0;

    const double f00 = field[grid.index(ix0, iy0)];
    const double f10 = field[grid.index(ix1, iy0)];
    const double f01 = field[grid.index(ix0, iy1)];
    const double f11 = field[grid.index(ix1, iy1)];

    return (1.0 - tx) * (1.0 - ty) * f00
         + tx         * (1.0 - ty) * f10
         + (1.0 - tx) * ty         * f01
         + tx         * ty         * f11;
}

void computeDensityGradient(const BinGrid &grid,
                            const vector<double> &fieldX,
                            const vector<double> &fieldY,
                            const vector<POS_2D> &centers,
                            const vector<double> &areas,
                            vector<double> &gx,
                            vector<double> &gy)
{
    assert(fieldX.size() == grid.binCount());
    assert(fieldY.size() == grid.binCount());
    assert(centers.size() == areas.size());

    gx.assign(centers.size(), 0.0);
    gy.assign(centers.size(), 0.0);

    for (size_t i = 0; i < centers.size(); ++i)
    {
        const double q = areas[i];
        gx[i] = q * sampleBilinear(grid, fieldX, centers[i].x, centers[i].y);
        gy[i] = q * sampleBilinear(grid, fieldY, centers[i].x, centers[i].y);
    }
}

void computeDensityGradientExact(const BinGrid &grid,
                                 const vector<double> &phi,
                                 const vector<POS_2D> &centers,
                                 const vector<double> &widths,
                                 const vector<double> &heights,
                                 vector<double> &gx,
                                 vector<double> &gy)
{
    assert(phi.size() == grid.binCount());
    assert(centers.size() == widths.size());
    assert(centers.size() == heights.size());

    gx.assign(centers.size(), 0.0);
    gy.assign(centers.size(), 0.0);

    const double llx = grid.core.ll.x, lly = grid.core.ll.y;
    const double urx = grid.core.ur.x, ury = grid.core.ur.y;

    for (size_t i = 0; i < centers.size(); ++i)
    {
        const double hw = 0.5 * widths[i];
        const double hh = 0.5 * heights[i];
        const double x0 = (double)centers[i].x - hw;
        const double x1 = (double)centers[i].x + hw;
        const double y0 = (double)centers[i].y - hh;
        const double y1 = (double)centers[i].y + hh;

        if (x1 <= llx || x0 >= urx || y1 <= lly || y0 >= ury) continue;

        const double cx0 = max(x0, llx), cx1 = min(x1, urx);
        const double cy0 = max(y0, lly), cy1 = min(y1, ury);

        int ix0 = (int)floor((cx0 - llx) / grid.binW);
        int ix1 = (int)ceil ((cx1 - llx) / grid.binW) - 1;
        int iy0 = (int)floor((cy0 - lly) / grid.binH);
        int iy1 = (int)ceil ((cy1 - lly) / grid.binH) - 1;

        if (ix0 < 0) ix0 = 0;
        if (iy0 < 0) iy0 = 0;
        if (ix1 >= grid.nx) ix1 = grid.nx - 1;
        if (iy1 >= grid.ny) iy1 = grid.ny - 1;
        if (ix1 < ix0 || iy1 < iy0) continue;

        for (int iy = iy0; iy <= iy1; ++iy)
        {
            const double by0 = lly + (double)iy       * grid.binH;
            const double by1 = lly + (double)(iy + 1) * grid.binH;
            const double oy  = min(cy1, by1) - max(cy0, by0);
            if (oy <= 0.0) continue;

            // ∂oy/∂cy：上边缘落在该 Bin 内时 +1，下边缘落在该 Bin 内时 -1
            double doy = 0.0;
            if (y1 < by1 && y1 > by0) doy += 1.0;
            if (y0 > by0 && y0 < by1) doy -= 1.0;

            for (int ix = ix0; ix <= ix1; ++ix)
            {
                const double bx0 = llx + (double)ix       * grid.binW;
                const double bx1 = llx + (double)(ix + 1) * grid.binW;
                const double ox  = min(cx1, bx1) - max(cx0, bx0);
                if (ox <= 0.0) continue;

                double dox = 0.0;
                if (x1 < bx1 && x1 > bx0) dox += 1.0;
                if (x0 > bx0 && x0 < bx1) dox -= 1.0;

                const int b = grid.index(ix, iy);
                gx[i] += dox * oy * phi[b];
                gy[i] += ox * doy * phi[b];
            }
        }
    }
}

double densityEnergy(const BinGrid &grid,
                     const vector<double> &rho,
                     const vector<double> &phi)
{
    assert(rho.size() == grid.binCount());
    assert(phi.size() == grid.binCount());

    double sum = 0.0;
    for (size_t b = 0; b < rho.size(); ++b)
        sum += rho[b] * phi[b];
    return 0.5 * sum * grid.binArea();
}

} // namespace PLACEMENT
