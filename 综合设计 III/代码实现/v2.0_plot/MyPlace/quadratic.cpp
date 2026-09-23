#include "myplace.h"
#include "sparse_solver.h"
#include <cstdio>

// ===========================================================================
// 任务4 阶段 C：二次方程解析布局
//
// 核心思想：暂时忽略「单元不重叠」这个约束，只最小化线长。
// 把线长写成关于单元位置的二次函数，令导数为零得到一个线性方程组，
// 解出来就是线长最优的位置（会有大量重叠，那是任务5 要解决的问题）。
//
// ---------------------------------------------------------------------------
// 一、目标函数怎么来的
//
// 对一对引脚 p（属于单元 a）、q（属于单元 b），设单元位置用**中心** c 表示，
// 引脚相对各自中心的偏移为 o_p、o_q，则这一对的线长能量是
//
//     E_pair = w · ( (c_a + o_p) - (c_b + o_q) )²
//
// 记 d = o_p - o_q（是个常数），则
//
//     E_pair = w · (c_a - c_b + d)²
//
// 把整个电路所有引脚对的能量加起来，就是关于位置向量 x 的二次型
//
//     E(x) = xᵀA x + βᵀx + const
//
// 求导令其为零：∇E = 2Ax + β = 0 。把 β 的一半挪到右边，得到要解的方程
//
//     A x = b ,  b := -β/2
//
// 这个 b 的定义让下面三张表的符号干净（指引里 b 与 Ax=-b/2 两处差了一个因子 2，
// 属于文档内部不自洽；这里按自己的推导实现，并用 thin1 手算与 scipy 双向验证）。
//
// ---------------------------------------------------------------------------
// 二、累积规则（每对引脚 p∈a, q∈b，记 d = o_p - o_q）
//
//   a 可移动            : A[a][a] += w ,  b[a] += w · t_a
//   b 可移动            : A[b][b] += w ,  b[b] += w · t_b
//   a、b 均可移动       : A[a][b] -= w ,  A[b][a] -= w
//
//   其中目标项 t 取决于对端是不是终端：
//     t_a = (b 可移动) ? -d      : (c_b - d)     // c_b 是终端的中心坐标，已知量
//     t_b = (a 可移动) ? +d      : (c_a + d)
//
//   两种要跳过的退化情况：
//     - a、b 都是终端        → 该对全是已知量，对未知数没有约束
//     - a == b（同一单元）   → (c+o_p)-(c+o_q) = o_p-o_q 是常数，没有自由度
//
// ---------------------------------------------------------------------------
// 三、预条件与权重
//
//   w = W_net / (k-1)   （k 是网络的引脚数）
//   这样每个单元在该网络上分到的对角元恰好是 W_net，与网络度数无关，
//   否则那个 2271 度的网络会凭一己之力压垮整个系统（它单独产生 258 万对）。
//
//   W_net 默认 1；开启重加权后 W_net = refSpan / (span + minNetSpan)，
//   refSpan 是全部网络跨度的均值——归一化是为了让矩阵的量级在各轮之间保持稳定，
//   否则锚定项 eps 的相对强度会随轮次漂移。
//
// ---------------------------------------------------------------------------
// 四、为什么必须有锚定项
//
//   adaptec1 里有 1348 个「度数 = 1」的网络。一个单元如果只连这种网络，
//   它在 A 里的整行都是 0，矩阵奇异，BiCGSTAB 必然发散。
//   做法是给每个可移动单元加一个很弱的弹簧，把它拴在核心区域中心：
//       A[i][i] += eps ,  b[i] += eps · coreCenter
//   对连接正常的单元这个项可以忽略，对孤立单元它就是唯一的约束。
//
// ---------------------------------------------------------------------------
// 五、稀疏矩阵的存法
//
//   A 是对称的，所以只存「对角 + 严格下三角」，matvec 时镜像到上三角。
//   这样三元组数减半（752 万对 → 752 万个三元组），内存和排序时间都省一半。
// ===========================================================================

namespace PLACEMENT
{
namespace
{

// ---------------------------------------------------------------------------
// 网络当前的跨度（用绝对引脚位置算 HPWL），重加权时要用
// ---------------------------------------------------------------------------
double netSpan(const Net *net)
{
    double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    int valid = 0;
    for (size_t i = 0; i < net->netPins.size(); i++)
    {
        const Pin *pin = net->netPins[i];
        if (!pin || !pin->module) continue;
        POS_2D p = pinAbsPos(pin);
        if (valid == 0) { minX = maxX = p.x; minY = maxY = p.y; }
        else
        {
            if (p.x < minX) minX = p.x;
            if (p.x > maxX) maxX = p.x;
            if (p.y < minY) minY = p.y;
            if (p.y > maxY) maxY = p.y;
        }
        valid++;
    }
    if (valid < 2) return 0.0;
    return (maxX - minX) + (maxY - minY);
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// 二次方程解析布局主流程
// ---------------------------------------------------------------------------
void quadraticPlacement(PlaceData &db, const QuadraticOptions &opt,
                        PlacementResult &res)
{
    res.hpwlInitial = calcTotalHPWL(db);

    const int M = (int)db.Nodes.size();          // 未知量个数 = 可移动单元数
    if (M == 0) { res.hpwlFinal = res.hpwlInitial; return; }

    // 单元全局 idx -> 未知量槽位；终端映射到 -1
    vector<int> slot(db.moduleCount, -1);
    for (int i = 0; i < M; i++) slot[db.Nodes[i]->idx] = i;

    const POS_2D coreCenter = db.chipRegion.getCenter();
    const float llx = db.chipRegion.ll.x, lly = db.chipRegion.ll.y;
    const float urx = db.chipRegion.ur.x, ury = db.chipRegion.ur.y;

    // ---- 初值：所有可移动单元的中心都挪到核心区域中心 ----
    // （指引 §3.5 第二步）。这个初值本身没有信息量，但它是良定义的起点，
    // 让每一轮求解都从同一个状态出发，实验可复现。
    vector<double> x(M), y(M);
    for (int i = 0; i < M; i++)
    {
        Module *m = db.Nodes[i];
        x[i] = coreCenter.x;
        y[i] = coreCenter.y;
        m->center.x = coreCenter.x;
        m->center.y = coreCenter.y;
        m->coor.x = coreCenter.x - 0.5f * m->width;
        m->coor.y = coreCenter.y - 0.5f * m->height;
    }

    // 每轮复用的暂存区，避免反复分配
    vector<Triple> tri;
    vector<double> bx(M), by(M);
    vector<Pin *>  pins;

    int outerDone = 0;
    double prevHpwl = res.hpwlInitial;

    // 保留历史最优解。
    // 重加权不保证每轮都变好：thin1 上第 0 轮（均匀权重）HPWL 是 30，
    // 第 1 轮重加权后反而升到 37——因为那里只有 2 个网络、3 个单元，
    // 「按跨度重加权」没有足够的统计意义。
    // 迭代式算法不该越跑越差，所以每轮记下更优的位置，收尾时取最好的那个。
    vector<double> bestX = x, bestY = y;
    double bestHpwl = res.hpwlInitial;
    bool haveBest = false;

    for (int outer = 0; outer < opt.maxOuterIterations; outer++)
    {
        outerDone = outer + 1;

        // ---- (1) 决定这一轮的权重 ----
        // 第 0 轮用均匀权重；之后按网络跨度重加权。
        // 归一化系数 refSpan 让矩阵量级在各轮之间保持稳定。
        double refSpan = 1.0;
        if (opt.reweight && outer > 0)
        {
            double sum = 0.0;
            int cnt = 0;
            for (size_t e = 0; e < db.Nets.size(); e++)
            {
                double sp = netSpan(db.Nets[e]);
                if (sp > opt.minNetSpan) { sum += sp; cnt++; }
            }
            refSpan = (cnt > 0) ? (sum / cnt) : 1.0;
        }

        // ---- (2) 建三元组 ----
        tri.clear();
        bx.assign(M, 0.0);
        by.assign(M, 0.0);
        vector<double> diagAcc(M, 0.0);       // 对角先稠密累加，最后一并输出

        for (size_t e = 0; e < db.Nets.size(); e++)
        {
            Net *net = db.Nets[e];

            pins.clear();
            for (size_t i = 0; i < net->netPins.size(); i++)
            {
                Pin *p = net->netPins[i];
                if (p && p->module) pins.push_back(p);
            }
            const int k = (int)pins.size();
            if (k < 2) continue;              // 度数 0/1 的网络不产生任何约束

            double W = 1.0;
            if (opt.reweight && outer > 0)
            {
                double sp = netSpan(net);
                if (sp < opt.minNetSpan) sp = opt.minNetSpan;
                W = refSpan / sp;
                // 夹一下，避免个别极端网络把量级带偏
                if (W > 20.0) W = 20.0;
                if (W < 0.05) W = 0.05;
            }
            const double w = W / (double)(k - 1);

            for (int i = 0; i < k; i++)
            {
                const Pin *pi = pins[i];
                const int ia = slot[pi->module->idx];
                const bool aMovable = (ia >= 0);

                for (int j = i + 1; j < k; j++)
                {
                    const Pin *pj = pins[j];
                    const int ib = slot[pj->module->idx];
                    const bool bMovable = (ib >= 0);

                    if (!aMovable && !bMovable) continue;   // 都是终端：纯常数
                    if (aMovable && bMovable && ia == ib) continue; // 同一单元

                    const double dx = pi->offset.x - pj->offset.x;
                    const double dy = pi->offset.y - pj->offset.y;

                    if (aMovable)
                    {
                        diagAcc[ia] += w;
                        const double tx = bMovable ? -dx : ((double)pj->module->center.x - dx);
                        const double ty = bMovable ? -dy : ((double)pj->module->center.y - dy);
                        bx[ia] += w * tx;
                        by[ia] += w * ty;
                    }
                    if (bMovable)
                    {
                        diagAcc[ib] += w;
                        const double tx = aMovable ? dx : ((double)pi->module->center.x + dx);
                        const double ty = aMovable ? dy : ((double)pi->module->center.y + dy);
                        bx[ib] += w * tx;
                        by[ib] += w * ty;
                    }
                    if (aMovable && bMovable)
                    {
                        // 只存严格下三角：小的那个当 row
                        int r = (ia < ib) ? ib : ia;
                        int c = (ia < ib) ? ia : ib;
                        Triple t1; t1.row = r; t1.col = c; t1.val = -w;
                        tri.push_back(t1);
                    }
                }
            }
        }

        // ---- (3) 锚定项：把每个可移动单元轻轻拴在核心区域中心 ----
        // 没有它，只连「度数=1 网络」的单元会让 A 出现全零行，矩阵奇异。
        for (int i = 0; i < M; i++)
        {
            diagAcc[i] += opt.anchorEpsilon;
            bx[i] += opt.anchorEpsilon * coreCenter.x;
            by[i] += opt.anchorEpsilon * coreCenter.y;
        }

        // 对角元也走三元组通道，统一进 A
        for (int i = 0; i < M; i++)
        {
            Triple t; t.row = i; t.col = i; t.val = diagAcc[i];
            tri.push_back(t);
        }

        // ---- (4) 组装 CSR 并求解 ----
        SymCsrMatrix A;
        A.build(M, tri);                 // tri 被就地消费
        A.regularizeDiagonal(1e-12);

        vector<double> solX = x, solY = y;      // 热启动：以上一轮的位置为初值
        BicgstabResult rx = bicgstab(A, bx, solX, opt.innerTolerance, opt.maxInnerIterations);
        BicgstabResult ry = bicgstab(A, by, solY, opt.innerTolerance, opt.maxInnerIterations);

        res.lastInnerIterations = rx.iterations > ry.iterations ? rx.iterations : ry.iterations;
        res.lastResidual        = rx.residual > ry.residual ? rx.residual : ry.residual;

        // ---- (5) 写回位置并裁剪到核心区域 ----
        for (int i = 0; i < M; i++)
        {
            Module *m = db.Nodes[i];
            double cx = solX[i], cy = solY[i];
            const double hw = 0.5 * m->width, hh = 0.5 * m->height;

            if (opt.clipToCore)
            {
                if (cx - hw < llx) cx = llx + hw;
                if (cx + hw > urx) cx = urx - hw;
                if (cy - hh < lly) cy = lly + hh;
                if (cy + hh > ury) cy = ury - hh;

                // 单元比核心区域还宽时上面两条会互相打架，退化为居中
                if (hw * 2.0 > (double)(urx - llx)) cx = coreCenter.x;
                if (hh * 2.0 > (double)(ury - lly)) cy = coreCenter.y;
            }

            x[i] = cx;
            y[i] = cy;
            m->center.x = (float)cx;
            m->center.y = (float)cy;
            m->coor.x   = (float)(cx - hw);
            m->coor.y   = (float)(cy - hh);
        }

        // ---- (6) 记录这一轮的 HPWL，判断是否收敛 ----
        double hpwl = calcTotalHPWL(db);
        res.hpwlHistory.push_back(hpwl);

        if (!haveBest || hpwl < bestHpwl)
        {
            bestHpwl = hpwl;
            bestX = x;
            bestY = y;
            haveBest = true;
        }

        if (outer > 0 && prevHpwl > 0.0)
        {
            double gain = (prevHpwl - hpwl) / prevHpwl;
            if (gain < 1e-3) { prevHpwl = hpwl; break; }   // 改善不足 0.1%，收工
        }
        prevHpwl = hpwl;
    }

    // ---- (7) 收尾：把位置回退到历史最优的那一轮 ----
    // 注意 hpwlHistory 保留的是**每轮实际跑出来**的值（画收敛曲线用），
    // 而最终位置可能来自其中更早的一轮——两者不一致是有意的。
    for (int i = 0; i < M; i++)
    {
        Module *m = db.Nodes[i];
        double hw = 0.5 * m->width, hh = 0.5 * m->height;
        m->center.x = (float)bestX[i];
        m->center.y = (float)bestY[i];
        m->coor.x   = (float)(bestX[i] - hw);
        m->coor.y   = (float)(bestY[i] - hh);
    }

    res.outerIterations = outerDone;
    res.hpwlFinal = calcTotalHPWL(db);
}

} // namespace PLACEMENT
