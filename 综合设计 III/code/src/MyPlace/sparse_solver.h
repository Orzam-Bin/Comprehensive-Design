#ifndef SPARSE_SOLVER_H
#define SPARSE_SOLVER_H

#include "myplace.h"

// ===========================================================================
// 稀疏对称矩阵 + BiCGSTAB，供二次方程布局（阶段 C）与聚类簇间布局（阶段 D）共用。
//
// 存法：只存「对角 + 严格下三角」，matvec 时把下三角镜像到上三角。
// 二次方程布局的矩阵有 752 万个非零元，存满两遍要多占 90MB 并让排序时间翻倍，
// 而对称性本来就是免费的。
// ===========================================================================

namespace PLACEMENT
{

/** COO 三元组，构建 CSR 时的中间表示 */
struct Triple
{
    int row;
    int col;
    double val;
};

class SymCsrMatrix
{
public:
    int n;

    vector<int>    rowPtr;     // 长度 n+1
    vector<int>    colIndex;   // 长度 nnz，只含 col < row 的元素
    vector<double> values;     // 长度 nnz
    vector<double> diag;       // 长度 n

    SymCsrMatrix() : n(0) {}

    /**
     * 由三元组表构建。tri 会被**就地**排序、去重合并，调用后内容不再有效
     * （这样避免再开一份同样大的数组，752 万条三元组就是 120MB）。
     * 对角元素从三元组里挑出来单独存 diag，不进 CSR。
     */
    void build(int n_, vector<Triple> &tri);

    /** 把对角元抬到至少 eps，保证可逆 */
    void regularizeDiagonal(double eps);

    /** y = A x，利用对称性把下三角镜像到上三角 */
    void matvec(const vector<double> &x, vector<double> &y) const;

    /** Jacobi 预条件：z = D⁻¹ r */
    void jacobiApply(const vector<double> &r, vector<double> &z) const;

    /** 非零元个数（下三角 + 对角） */
    size_t nonZeros() const { return values.size() + (size_t)n; }
};

struct BicgstabResult
{
    bool   converged;
    int    iterations;
    double residual;      // 相对残差 ||r|| / ||b||
};

/**
 * BiCGSTAB（稳定双共轭梯度法）解 A x = b。
 *
 * 为什么不用 CG：CG 要求对称正定，而终端被消元进 b 之后矩阵数值上未必正定，
 * BiCGSTAB 对这类系统更稳。
 *
 * @param x 传入时作为初值（热启动），传出时为解
 */
BicgstabResult bicgstab(const SymCsrMatrix &A,
                        const vector<double> &b,
                        vector<double> &x,
                        double tol,
                        int    maxIter);

/** 向量点积 / 二范数，求解器与外部统计共用 */
double dotProduct(const vector<double> &a, const vector<double> &b);
double l2Norm(const vector<double> &a);

} // namespace PLACEMENT

#endif
