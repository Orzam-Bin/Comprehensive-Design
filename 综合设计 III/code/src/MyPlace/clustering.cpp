#include "myplace.h"
#include "sparse_solver.h"
#include <random>
#include <cstdio>

// ===========================================================================
// 任务4 阶段 D：聚类驱动布局
//
// 思路：21 万个标准单元直接摆是没法摆的（自由度太高，任何迭代式方法都收敛不动），
// 所以先把它们聚成一百来个「簇」，把簇当成质点做一次粗粒度的布局，
// 再在每个簇自己的矩形范围内把单元填进去。
//
// ---------------------------------------------------------------------------
// 一、为什么用多级重边匹配，而不是「每次挑权重最大的簇对合并」
//
// 指引 §步骤2 写的是后者：反复找权重最大的一对合并，直到簇数达标。
// 但那是 O(合并次数 × 找最大对的代价) 的写法：adaptec1 要合并 21 万次，
// 每次都要在 700 万条边里找最大，再加上哈希表维护，实测量级不可接受。
//
// 多级重边匹配（METIS 粗化的标准做法）把这件事变成：
//   每一层，所有节点各自挑一个「未配对的、权重最大的邻居」配对，
//   一层最多减半；210904 → 120 需要约 11 层，每层 O(E)，总计约 1 亿次操作。
// 结果同样是「连接紧密的单元聚成一簇」，而且天然保证簇内高内聚。
//
// ---------------------------------------------------------------------------
// 二、簇间摆位
//
// 粗化完之后只剩一百来个簇，直接复用阶段 C 的二次方程求解器：
// 目标还是最小化 Σ w_ij·(c_i - c_j)²，只不过求和范围从引脚对变成簇对。
// 终端的影响以「每簇累加的锚定项」形式进入右端项 b（与阶段 C 里终端的情形同一套推导）。
//
// 解完之后簇之间会有大量重叠。任务4 的目标函数只有线长，密度是任务5 的事，
// 所以默认**不做**任何推开（ClusterOptions::spreadPasses = 0）。
//
// 推开这件事看起来「更合理」，实测却是每一轮都在摧毁线长（adaptec1，150 簇）：
//     0 轮 99.7M / 1 轮 187.9M / 2 轮 228.9M / 5 轮 310.0M / 40 轮 543.7M
// 原因是 150 个簇矩形要互不重叠就得摊满整个核心区，线长最优结构被摧毁。
// 代码保留了这个能力（O(N²) 一轮才一万次，很便宜），用于量化「线长 ↔ 密度」的取舍。
//
// ---------------------------------------------------------------------------
// 三、簇内填充
//
// 把簇内单元按宽度降序排序，在一行行宽度为 rectW 的「货架」上依次摆放
// （shelf packing），摆完把整块的包围盒平移到簇中心。
// 指引写的是「均匀切成 N 个小格子」，但格子等分的话宽单元会塞不进去，
// 按宽度降序的 shelf 更稳。
// ===========================================================================

namespace PLACEMENT
{

namespace
{

/** 带权无向图，对称存储（每条边出现两次），簇化时逐层重建 */
struct ClusterGraph
{
    int n;
    vector<int>   rowPtr;
    vector<int>   col;
    vector<float> val;

    ClusterGraph() : n(0) {}

    /** 由 (row, col, val) 三元组构建，三元组会被就地消费 */
    void build(int n_, vector<Triple> &tri)
    {
        n = n_;
        sort(tri.begin(), tri.end(), tripleLessLocal);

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
            if (v != 0.0 && r != c)
            {
                tri[w].row = r; tri[w].col = c; tri[w].val = v; w++;
            }
        }
        tri.resize(w);

        rowPtr.assign(n + 1, 0);
        for (size_t k = 0; k < tri.size(); k++) rowPtr[tri[k].row + 1]++;
        for (int r = 0; r < n; r++) rowPtr[r + 1] += rowPtr[r];

        col.resize(tri.size());
        val.resize(tri.size());
        for (size_t k = 0; k < tri.size(); k++)
        {
            col[k] = tri[k].col;
            val[k] = (float)tri[k].val;
        }
    }

    static bool tripleLessLocal(const Triple &a, const Triple &b)
    {
        if (a.row != b.row) return a.row < b.row;
        return a.col < b.col;
    }
};

/** 一个簇：成员、总面积、包围盒、中心 */
struct Cluster
{
    vector<int> members;      // 单元在 db.Nodes 里的下标
    double area;
    POS_2D center;
    double rectW, rectH;

    Cluster() : area(0.0), rectW(0.0), rectH(0.0) { center.SetZero(); }
};

} // anonymous namespace

// ---------------------------------------------------------------------------
// 主流程
// ---------------------------------------------------------------------------
void clusterPlacement(PlaceData &db, const ClusterOptions &opt,
                      PlacementResult &res)
{
    res.hpwlInitial = calcTotalHPWL(db);

    const int M = (int)db.Nodes.size();
    if (M == 0) { res.hpwlFinal = res.hpwlInitial; return; }

    vector<int> slot(db.moduleCount, -1);
    for (int i = 0; i < M; i++) slot[db.Nodes[i]->idx] = i;

    const POS_2D coreCenter = db.chipRegion.getCenter();
    const float llx = db.chipRegion.ll.x, lly = db.chipRegion.ll.y;
    const float urx = db.chipRegion.ur.x, ury = db.chipRegion.ur.y;

    // =======================================================================
    // 第一步：建带权图，并顺带把「连到终端的拉力」按单元累加好
    //
    // 边权 w(i,j) = Σ_共享网络 1/(k-1)：跨网络归一化，否则 2271 度的网络
    // 会在图里形成一团把 21 万个节点全部连上的稠密子图（258 万条边）。
    // =======================================================================
    // 预留容量：三元组数组在 adaptec4 上要装两千万条，估小了 vector 会反复
    // 扩容（每次翻倍并复制），峰值内存会多出几百 MB。
    // 这里用 Σ k(k-1) 作上界——它等于「全部引脚对」的两倍（对称存两条），
    // 已经覆盖了后面会跳过的那几种退化情况，因此保证不会重分配。O(网络数) 即可算出。
    size_t tripleBound = 0;
    for (size_t e = 0; e < db.Nets.size(); e++)
    {
        size_t k = db.Nets[e]->netPins.size();
        tripleBound += k * (k - 1);
    }

    // 每个可移动单元从终端那里受到的拉力：Σw 与 Σw·目标位置
    vector<double> termW(M, 0.0), termTX(M, 0.0), termTY(M, 0.0);
    vector<Pin *> pins;

    vector<Triple> tri;
    tri.reserve(tripleBound);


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
        if (k < 2) continue;
        const double w = 1.0 / (double)(k - 1);

        for (int i = 0; i < k; i++)
        {
            const int ia = slot[pins[i]->module->idx];
            for (int j = i + 1; j < k; j++)
            {
                const int ib = slot[pins[j]->module->idx];
                if (ia < 0 && ib < 0) continue;

                const double dx = pins[i]->offset.x - pins[j]->offset.x;
                const double dy = pins[i]->offset.y - pins[j]->offset.y;

                if (ia >= 0 && ib >= 0)
                {
                    if (ia == ib) continue;
                    Triple t;
                    t.row = ia; t.col = ib; t.val = w; tri.push_back(t);
                    Triple t2;
                    t2.row = ib; t2.col = ia; t2.val = w; tri.push_back(t2);
                }
                else if (ia >= 0)
                {
                    // 对端是终端：把它的影响聚成作用在 ia 上的锚定项
                    // （推导同 quadratic.cpp 的终端情形）
                    termW[ia]  += w;
                    termTX[ia] += w * ((double)pins[j]->module->center.x - dx);
                    termTY[ia] += w * ((double)pins[j]->module->center.y - dy);
                }
                else
                {
                    termW[ib]  += w;
                    termTX[ib] += w * ((double)pins[i]->module->center.x + dx);
                    termTY[ib] += w * ((double)pins[i]->module->center.y + dy);
                }
            }
        }
    }

    ClusterGraph graph;
    graph.build(M, tri);

    // level-0 的三元组数组在 adaptec4 上约 400MB，而 graph 已经把它转成了
    // col/val 两份数组。这里显式交还，否则它会和粗化循环里的 nextTri
    // 同时占着内存，峰值比实际需要的高出一大截（实测 1.58GB → 见提交说明）。
    {
        vector<Triple> empty;
        tri.swap(empty);
    }

    // =======================================================================
    // 第二步：多级重边匹配粗化
    // =======================================================================
    vector<int> nodeToCluster(M);
    for (int i = 0; i < M; i++) nodeToCluster[i] = i;
    int nClusters = M;

    mt19937 gen(20260923u);
    vector<Triple> nextTri;
    int levels = 0;
    res.clusterHistory.push_back(M);           // 第 0 项是粗化前的节点数

    while (nClusters > opt.targetClusters && levels < opt.maxLevels)
    {
        // ---- 匹配：按随机顺序，每个未配对节点挑权重最大的未配对邻居 ----
        //
        // 本层最多合并 budget 对。没有这个上限的话，逐层减半只能落在
        // 210904/2^k = 206 / 103 / 51 / 26 这些点上，想停在 50-200 之间还行，
        // 但一旦目标小于 51 就会一步过冲到 26（直接跌破验收区间）。
        // 加上配额后，最后一层只合并刚好够的那几对，簇数精确命中目标。
        const int half = (nClusters + 1) / 2;
        const int floorCount = (opt.targetClusters > half) ? opt.targetClusters : half;
        const int budget = nClusters - floorCount;

        vector<int> mate(nClusters, -1);
        vector<int> order(nClusters);
        for (int i = 0; i < nClusters; i++) order[i] = i;
        shuffle(order.begin(), order.end(), gen);

        int merged = 0;
        for (size_t oi = 0; oi < order.size() && merged < budget; oi++)
        {
            const int u = order[oi];
            if (mate[u] != -1) continue;

            int best = -1;
            float bestW = 0.0f;
            for (int k = graph.rowPtr[u]; k < graph.rowPtr[u + 1]; k++)
            {
                const int v = graph.col[k];
                if (v == u || mate[v] != -1) continue;
                if (graph.val[k] > bestW) { bestW = graph.val[k]; best = v; }
            }

            if (best < 0)
            {
                // 孤立节点（比如只连「度数=1 的网络」）找不到任何邻居，
                // 退而求其次随便配一个未配对的，否则它永远不合并，簇数降不下来
                for (size_t oj = 0; oj < order.size(); oj++)
                {
                    const int v = order[oj];
                    if (v != u && mate[v] == -1) { best = v; break; }
                }
            }
            if (best >= 0) { mate[u] = best; mate[best] = u; merged++; }
        }

        // ---- 分配新编号 ----
        vector<int> newNode(nClusters, -1);
        int next = 0;
        for (int u = 0; u < nClusters; u++)
        {
            if (newNode[u] != -1) continue;
            newNode[u] = next;
            if (mate[u] != -1) newNode[mate[u]] = next;
            next++;
        }
        if (next >= nClusters) break;          // 没有缩减，别再转了

        // ---- 重建上一层图：映射后合并重边 ----
        // 每条无向边只处理一次（row < col），映射后同时补对称的两条
        nextTri.clear();
        for (int u = 0; u < nClusters; u++)
        {
            for (int k = graph.rowPtr[u]; k < graph.rowPtr[u + 1]; k++)
            {
                const int v = graph.col[k];
                if (v <= u) continue;
                const int cu = newNode[u], cv = newNode[v];
                if (cu == cv) continue;        // 变成簇内边，丢弃
                Triple t;
                t.row = cu; t.col = cv; t.val = graph.val[k]; nextTri.push_back(t);
                t.row = cv; t.col = cu; nextTri.push_back(t);
            }
        }

        graph.build(next, nextTri);
        for (int i = 0; i < M; i++) nodeToCluster[i] = newNode[nodeToCluster[i]];
        nClusters = next;
        levels++;
        res.clusterHistory.push_back(nClusters);   // 本层粗化后的簇数
    }

    res.clusterCount  = nClusters;
    res.clusterLevels = levels;

    // =======================================================================
    // 第三步：把单元按最终归属聚成簇对象
    // =======================================================================
    vector<Cluster> clusters(nClusters);
    for (int i = 0; i < M; i++)
    {
        Cluster &c = clusters[nodeToCluster[i]];
        c.members.push_back(i);
        c.area += (double)db.Nodes[i]->area;
    }

    // 簇的矩形边长：让簇内单元按目标密度铺开
    for (int c = 0; c < nClusters; c++)
    {
        double side = sqrt(clusters[c].area / opt.clusterDensity);
        double maxW = 1.0;
        for (size_t k = 0; k < clusters[c].members.size(); k++)
        {
            double w = db.Nodes[clusters[c].members[k]]->width;
            if (w > maxW) maxW = w;
        }
        clusters[c].rectW = (side > maxW) ? side : maxW;
        clusters[c].rectH = side;
    }

    // =======================================================================
    // 第四步：簇间摆位——解一个缩小的二次方程
    // =======================================================================
    {
        vector<Triple> ctri;
        ctri.reserve(graph.rowPtr[nClusters] + nClusters);

        // 对角要先攒着：拉普拉斯型的矩阵，每参与一条边 (u,v)，
        // u 和 v 的对角各自 +w，同时两边各有一条 -w 的非对角。
        // 只写非对角、漏掉对角的话，矩阵量级整体偏小，
        // 解出来的簇位置会被终端拉力拽过头（这个 bug 曾让簇数与 HPWL 的关系完全乱掉）。
        vector<double> diagExtra(nClusters, 0.0), bx(nClusters, 0.0), by(nClusters, 0.0);

        for (int u = 0; u < nClusters; u++)
            for (int k = graph.rowPtr[u]; k < graph.rowPtr[u + 1]; k++)
            {
                const int v = graph.col[k];
                if (v <= u) continue;          // 每条无向边只处理一次，再手动补对称
                const double w = graph.val[k];

                diagExtra[u] += w;
                diagExtra[v] += w;

                Triple t;
                t.row = u; t.col = v; t.val = -w; ctri.push_back(t);
                t.row = v; t.col = u; t.val = -w; ctri.push_back(t);
            }

        // 把每个簇从终端那里受的拉力汇总起来
        for (int i = 0; i < M; i++)
        {
            if (termW[i] == 0.0) continue;
            const int c = nodeToCluster[i];
            diagExtra[c] += termW[i];
            bx[c] += termTX[i];
            by[c] += termTY[i];
        }

        // 悬挂项：没连终端的簇也要有个约束，否则矩阵奇异（同阶段 C 的锚定项）
        const double eps = 1e-3;
        for (int c = 0; c < nClusters; c++)
        {
            diagExtra[c] += eps;
            bx[c] += eps * coreCenter.x;
            by[c] += eps * coreCenter.y;
        }

        for (int c = 0; c < nClusters; c++)
        {
            Triple t; t.row = c; t.col = c; t.val = diagExtra[c]; ctri.push_back(t);
        }

        SymCsrMatrix A;
        A.build(nClusters, ctri);
        A.regularizeDiagonal(1e-12);

        vector<double> sx(nClusters, coreCenter.x), sy(nClusters, coreCenter.y);
        bicgstab(A, bx, sx, 1e-12, 10000);
        bicgstab(A, by, sy, 1e-12, 10000);

        for (int c = 0; c < nClusters; c++)
        {
            clusters[c].center.x = (float)sx[c];
            clusters[c].center.y = (float)sy[c];
        }
    }

    // 解出来的簇都挤在中间，做几步很轻的两两推开，让簇矩形不至于叠死。
    // 只推不重新求解是有意为之：任务4 不负责密度（那是任务5），
    // 这里只需要给簇内填充腾出地方。
    for (int pass = 0; pass < opt.spreadPasses; pass++)
    {
        int moved = 0;
        for (int a = 0; a < nClusters; a++)
        {
            for (int b = a + 1; b < nClusters; b++)
            {
                double aw = clusters[a].rectW * 0.5, ah = clusters[a].rectH * 0.5;
                double bw = clusters[b].rectW * 0.5, bh = clusters[b].rectH * 0.5;
                double dx = clusters[b].center.x - clusters[a].center.x;
                double dy = clusters[b].center.y - clusters[a].center.y;
                double ox = (aw + bw) - fabs(dx);
                double oy = (ah + bh) - fabs(dy);
                if (ox <= 0.0 || oy <= 0.0) continue;

                if (ox < oy)
                {
                    double s = (dx >= 0.0 ? 1.0 : -1.0) * ox * 0.5;
                    clusters[a].center.x -= (float)s;
                    clusters[b].center.x += (float)s;
                }
                else
                {
                    double s = (dy >= 0.0 ? 1.0 : -1.0) * oy * 0.5;
                    clusters[a].center.y -= (float)s;
                    clusters[b].center.y += (float)s;
                }
                moved++;
            }
        }
        // 推开之后把簇矩形夹回核心区域
        for (int c = 0; c < nClusters; c++)
        {
            double hw = clusters[c].rectW * 0.5, hh = clusters[c].rectH * 0.5;
            double cx = clusters[c].center.x, cy = clusters[c].center.y;
            if (hw * 2.0 > (double)(urx - llx)) cx = coreCenter.x;
            else { if (cx - hw < llx) cx = llx + hw; if (cx + hw > urx) cx = urx - hw; }
            if (hh * 2.0 > (double)(ury - lly)) cy = coreCenter.y;
            else { if (cy - hh < lly) cy = lly + hh; if (cy + hh > ury) cy = ury - hh; }
            clusters[c].center.x = (float)cx;
            clusters[c].center.y = (float)cy;
        }
        if (moved == 0) break;
    }

    // =======================================================================
    // 第五步：簇内填充——按宽度降序做货架摆放，再把整块居中到簇中心
    // =======================================================================
    vector<int> order;
    for (int c = 0; c < nClusters; c++)
    {
        Cluster &cl = clusters[c];
        if (cl.members.empty()) continue;

        order = cl.members;
        sort(order.begin(), order.end(), [&db](int a, int b) {
            return db.Nodes[a]->width > db.Nodes[b]->width;
        });

        const double startX = cl.center.x - cl.rectW * 0.5;
        const double startY = cl.center.y - cl.rectH * 0.5;

        // 先按需摆，记录实际用到的包围盒
        double x = startX, y = startY;
        double minX = startX, maxX = startX, minY = startY, maxY = startY;
        double rowH = 0.0;
        for (size_t k = 0; k < order.size(); k++)
        {
            Module *m = db.Nodes[order[k]];

            if (x + m->width > startX + cl.rectW && x > startX)
            {
                x = startX;
                y += rowH;
                rowH = 0.0;
            }
            if (m->height > rowH) rowH = m->height;

            m->coor.x = (float)x;
            m->coor.y = (float)y;
            if (x < minX) minX = x;
            if (x + m->width > maxX) maxX = x + m->width;
            if (y < minY) minY = y;
            if (y + m->height > maxY) maxY = y + m->height;
            x += m->width;
        }

        // 把实际块居中到簇中心（shelf packing 的块通常比 rect 小）
        double shiftX = cl.center.x - 0.5 * (minX + maxX);
        double shiftY = cl.center.y - 0.5 * (minY + maxY);
        for (size_t k = 0; k < order.size(); k++)
        {
            Module *m = db.Nodes[order[k]];
            m->coor.x += (float)shiftX;
            m->coor.y += (float)shiftY;
        }
    }

    // =======================================================================
    // 第六步：夹回核心区域，并同步 center（HPWL 读的是 center）
    // =======================================================================
    for (int i = 0; i < M; i++)
    {
        Module *m = db.Nodes[i];
        double hw = 0.5 * m->width, hh = 0.5 * m->height;
        double cx = m->coor.x + hw, cy = m->coor.y + hh;

        if (hw * 2.0 > (double)(urx - llx)) cx = coreCenter.x;
        else { if (cx - hw < llx) cx = llx + hw; if (cx + hw > urx) cx = urx - hw; }
        if (hh * 2.0 > (double)(ury - lly)) cy = coreCenter.y;
        else { if (cy - hh < lly) cy = lly + hh; if (cy + hh > ury) cy = ury - hh; }

        m->center.x = (float)cx;
        m->center.y = (float)cy;
        m->coor.x   = (float)(cx - hw);
        m->coor.y   = (float)(cy - hh);
    }

    res.hpwlFinal = calcTotalHPWL(db);
}

} // namespace PLACEMENT
