#include "sparse_solver.h"

namespace PLACEMENT
{

namespace
{
    inline bool tripleLess(const Triple &a, const Triple &b)
    {
        if (a.row != b.row) return a.row < b.row;
        return a.col < b.col;
    }
}

// ---------------------------------------------------------------------------
// 构建 CSR：就地排序 → 同名累加 → 拆出对角 → 前缀和
// ---------------------------------------------------------------------------
void SymCsrMatrix::build(int n_, vector<Triple> &tri)
{
    n = n_;
    diag.assign(n, 0.0);

    sort(tri.begin(), tri.end(), tripleLess);

    // 就地合并同名的 (row,col)
    size_t w = 0, i = 0;
    while (i < tri.size())
    {
        int r = tri[i].row, c = tri[i].col;
        double v = 0.0;
        while (i < tri.size() && tri[i].row == r && tri[i].col == c)
        {
            v += tri[i].val;
            i++;
        }
        tri[w].row = r;
        tri[w].col = c;
        tri[w].val = v;
        w++;
    }
    tri.resize(w);

    // 对角单独收走，其余按严格下三角建 CSR
    vector<Triple> offDiag;
    offDiag.reserve(tri.size());
    for (size_t k = 0; k < tri.size(); k++)
    {
        if (tri[k].row == tri[k].col) diag[tri[k].row] += tri[k].val;
        else                          offDiag.push_back(tri[k]);
    }

    rowPtr.assign(n + 1, 0);
    for (size_t k = 0; k < offDiag.size(); k++)
        rowPtr[offDiag[k].row + 1]++;
    for (int r = 0; r < n; r++)
        rowPtr[r + 1] += rowPtr[r];

    colIndex.resize(offDiag.size());
    values.resize(offDiag.size());
    for (size_t k = 0; k < offDiag.size(); k++)
    {
        colIndex[k] = offDiag[k].col;
        values[k]   = offDiag[k].val;
    }
}

void SymCsrMatrix::regularizeDiagonal(double eps)
{
    for (int i = 0; i < n; i++)
        if (diag[i] < eps) diag[i] = eps;
}

// ---------------------------------------------------------------------------
// matvec：先把对角铺满，再把下三角的每一项同时加到 (r,c) 与 (c,r)
// 因为只有加法，scatter 的顺序不影响结果
// ---------------------------------------------------------------------------
void SymCsrMatrix::matvec(const vector<double> &x, vector<double> &y) const
{
    y.assign(n, 0.0);
    for (int r = 0; r < n; r++) y[r] = diag[r] * x[r];

    for (int r = 0; r < n; r++)
    {
        double xr = x[r];
        for (int k = rowPtr[r]; k < rowPtr[r + 1]; k++)
        {
            int c = colIndex[k];
            double v = values[k];
            y[r] += v * x[c];
            y[c] += v * xr;
        }
    }
}

void SymCsrMatrix::jacobiApply(const vector<double> &r, vector<double> &z) const
{
    z.resize(n);
    for (int i = 0; i < n; i++)
        z[i] = (diag[i] != 0.0) ? r[i] / diag[i] : r[i];
}

// ---------------------------------------------------------------------------
// 向量工具
// ---------------------------------------------------------------------------
double dotProduct(const vector<double> &a, const vector<double> &b)
{
    double s = 0.0;
    for (size_t i = 0; i < a.size(); i++) s += a[i] * b[i];
    return s;
}

double l2Norm(const vector<double> &a)
{
    return sqrt(dotProduct(a, a));
}

// ---------------------------------------------------------------------------
// BiCGSTAB
//
// 每次迭代做两次 matvec（A·p̂ 与 A·ŝ）、两次预条件、若干点积与 axpy。
// 中断（breakdown）分三种：ρ 为零、r̂·v 为零、t·t 为零——
// 任一出现都说明迭代无法继续，直接退出并如实报告未收敛。
// ---------------------------------------------------------------------------
BicgstabResult bicgstab(const SymCsrMatrix &A,
                        const vector<double> &b,
                        vector<double> &x,
                        double tol,
                        int    maxIter)
{
    BicgstabResult res;
    res.converged  = false;
    res.iterations = 0;
    res.residual   = 0.0;

    const int n = A.n;
    if (n == 0) { res.converged = true; return res; }

    vector<double> r(n), rHat(n), p(n), v(n), s(n), t(n), pHat(n), sHat(n), tmp(n);

    double bNorm = l2Norm(b);
    if (bNorm == 0.0) bNorm = 1.0;

    A.matvec(x, tmp);
    for (int i = 0; i < n; i++) r[i] = b[i] - tmp[i];
    rHat = r;

    res.residual = l2Norm(r) / bNorm;
    if (res.residual <= tol) { res.converged = true; return res; }

    double rhoOld = 1.0, alpha = 1.0, omega = 1.0;
    p.assign(n, 0.0);
    v.assign(n, 0.0);

    for (int it = 1; it <= maxIter; it++)
    {
        double rho = dotProduct(rHat, r);
        if (fabs(rho) < 1e-300) break;

        if (it == 1)
        {
            p = r;
        }
        else
        {
            if (fabs(omega) < 1e-300) break;
            double beta = (rho / rhoOld) * (alpha / omega);
            for (int i = 0; i < n; i++)
                p[i] = r[i] + beta * (p[i] - omega * v[i]);
        }

        A.jacobiApply(p, pHat);
        A.matvec(pHat, v);

        double rv = dotProduct(rHat, v);
        if (fabs(rv) < 1e-300) break;
        alpha = rho / rv;

        for (int i = 0; i < n; i++) s[i] = r[i] - alpha * v[i];

        double sNorm = l2Norm(s) / bNorm;
        if (sNorm <= tol)
        {
            for (int i = 0; i < n; i++) x[i] += alpha * pHat[i];
            res.converged  = true;
            res.iterations = it;
            res.residual   = sNorm;
            return res;
        }

        A.jacobiApply(s, sHat);
        A.matvec(sHat, t);

        double tt = dotProduct(t, t);
        if (fabs(tt) < 1e-300) break;
        omega = dotProduct(t, s) / tt;

        for (int i = 0; i < n; i++) x[i] += alpha * pHat[i] + omega * sHat[i];
        for (int i = 0; i < n; i++) r[i] = s[i] - omega * t[i];

        res.residual = l2Norm(r) / bNorm;
        if (res.residual <= tol)
        {
            res.converged  = true;
            res.iterations = it;
            return res;
        }
        rhoOld = rho;
    }

    res.iterations = maxIter;
    return res;
}

} // namespace PLACEMENT
