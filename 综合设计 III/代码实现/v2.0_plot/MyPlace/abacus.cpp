#include "abacus.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

// ===========================================================================
// 任务7：Abacus clump 行内二次优化
//
// 对一段内按 targetX 升序的单元，目标是
//     min Σ (p_i - x_i0)²
//     s.t. p_{i+1} ≥ p_i + w_i，lo ≤ p_1，p_k + w_k ≤ hi
//
// 对连续的一段（clump），设 p_i = p + offset_i，最优
//     p = Σ(x_i0 - offset_i) / k
// 再投影到 site 网格与段边界；若与左邻居重叠，就合并两个 clump
// 后重算。合并后的 sumTarget 需要减去「右边 clump 的每个单元
// 都多了一个左宽偏移」：
//     sumTarget = L.sumTarget + R.sumTarget - L.width × R.count
// ===========================================================================

namespace PLACEMENT
{

namespace
{

bool cellLess(const AbacusCell &a, const AbacusCell &b)
{
    if (a.targetX != b.targetX) return a.targetX < b.targetX;
    const char *an = a.m ? a.m->name.c_str() : "";
    const char *bn = b.m ? b.m->name.c_str() : "";
    return strcmp(an, bn) < 0;
}

/**
 * clump 的最优左边界（site 单位）。
 *
 * 先取二次目标的无约束最优值并四舍五入到 site，
 * 再依次投影到 [lo, hi - width] 与 [prevEnd, +∞)。
 * 若 prevEnd > hi - width，返回 prevEnd；调用方会用
 * 「是否还有空间」检查强制合并。
 */
int optimalClumpX(const AbacusClump &c, int loSite, int hiSite, int prevEnd,
                  bool *prevBinds)
{
    const double mean = c.sumTarget / (double)c.count;
    int x = (int)std::llround(mean);

    if (x < loSite) x = loSite;
    const int maxX = hiSite - c.width;
    if (x > maxX) x = maxX;

    // 无约束最优位置被左邻居挡住：不能只把它夹到 prevEnd，
    // 否则得到的是「贴着左邻居」的局部解，而不是合并后的二次最优。
    // 标记出来，让调用方合并 clump 后重算。
    const bool binds = (x < prevEnd);
    if (binds) x = prevEnd;
    if (prevBinds) *prevBinds = binds;
    return x;
}

void mergeRightIntoLeft(AbacusClump &left, const AbacusClump &right)
{
    // 右边 clump 的每个单元 offset 都增加了 left.width，
    // 所以它的 Σ(x0 - offset) 减少了 left.width × right.count。
    left.sumTarget += right.sumTarget - (double)left.width * (double)right.count;
    left.width += right.width;
    left.count += right.count;
    left.last = right.last;
}

/**
 * clump 扫描核心。
 *
 * @param clumps 复用缓冲区；函数内部会 clear()。
 * @return false 表示段内总宽超过段长。
 */
bool sweepImpl(const AbacusSegment &seg,
               std::vector<AbacusCell> &cells,
               double *outCost,
               std::vector<AbacusClump> &clumps)
{
    clumps.clear();

    const int n = (int)cells.size();
    if (n <= 0)
    {
        if (outCost) *outCost = 0.0;
        return true;
    }

    long long totalWidth = 0;
    for (int i = 0; i < n; ++i)
    {
        if (cells[i].widthSites <= 0) return false;
        totalWidth += cells[i].widthSites;
    }
    if (totalWidth > (long long)seg.lengthSites()) return false;

    clumps.reserve((size_t)n);

    for (int i = 0; i < n; ++i)
    {
        AbacusClump cur;
        cur.first = cur.last = i;
        cur.width = cells[i].widthSites;
        cur.count = 1;
        cur.sumTarget = (cells[i].targetX - seg.origin) / seg.step;

        int prevEnd = clumps.empty()
                    ? seg.loSite
                    : clumps.back().x + clumps.back().width;
        bool prevBinds = false;
        cur.x = optimalClumpX(cur, seg.loSite, seg.hiSite, prevEnd, &prevBinds);

        // 需要合并的三种情况：
        //   1. 无约束最优位置被左邻居挡住（prevBinds）
        //   2. 夹到 prevEnd 后仍与左邻居重叠
        //   3. 段右侧已经没有空间
        // 只做 2/3 会漏掉「贴着左邻居」的次优解；thin1 就是一个例子。
        while (!clumps.empty())
        {
            const AbacusClump &left = clumps.back();
            const bool overlap = cur.x < left.x + left.width;
            const bool noRoom = cur.x + cur.width > seg.hiSite;
            if (!prevBinds && !overlap && !noRoom) break;

            // 合并方向：left 是左邻居，cur 是右侧新 clump。
            // 先拷贝 left（clumps.pop_back 会让引用失效），再合并。
            AbacusClump merged = left;
            mergeRightIntoLeft(merged, cur);
            clumps.pop_back();
            cur = merged;

            prevEnd = clumps.empty()
                    ? seg.loSite
                    : clumps.back().x + clumps.back().width;
            cur.x = optimalClumpX(cur, seg.loSite, seg.hiSite, prevEnd, &prevBinds);
        }

        clumps.push_back(cur);
    }

    // 写回 site 坐标并计算 Σ(xLegal - targetX)²
    double cost = 0.0;
    for (size_t c = 0; c < clumps.size(); ++c)
    {
        const AbacusClump &cl = clumps[c];
        int x = cl.x;
        for (int k = cl.first; k <= cl.last; ++k)
        {
            cells[k].xSite = x;
            const double xLegal = seg.origin + (double)x * seg.step;
            const double d = xLegal - cells[k].targetX;
            cost += d * d;
            x += cells[k].widthSites;
        }
    }

    if (outCost) *outCost = cost;
    return true;
}

} // anonymous namespace

bool sweepSegment(const AbacusSegment &seg,
                  std::vector<AbacusCell> &cells,
                  double *outCost)
{
    std::vector<AbacusClump> clumps;
    return sweepImpl(seg, cells, outCost, clumps);
}

bool AbacusEngine::trial(const AbacusSegment &seg,
                         const AbacusCell &cell,
                         double *outCost)
{
    ++trials_;

    scratch_.clear();
    scratch_.reserve(seg.cells.size() + 1);

    bool inserted = false;
    for (size_t i = 0; i < seg.cells.size(); ++i)
    {
        if (!inserted && cellLess(cell, seg.cells[i]))
        {
            scratch_.push_back(cell);
            inserted = true;
        }
        scratch_.push_back(seg.cells[i]);
    }
    if (!inserted) scratch_.push_back(cell);

    return sweepImpl(seg, scratch_, outCost, clumps_);
}

void AbacusEngine::commit(AbacusSegment &seg, const AbacusCell &cell)
{
    std::vector<AbacusCell>::iterator it =
        std::lower_bound(seg.cells.begin(), seg.cells.end(), cell, cellLess);
    seg.cells.insert(it, cell);

    double cost = 0.0;
    const bool ok = sweepImpl(seg, seg.cells, &cost, clumps_);
    assert(ok);
    if (!ok) return;   // Release 构建下保持段不变；调用方应已用 trial 预检

    seg.cost = cost;
    seg.usedSites = 0;
    for (size_t i = 0; i < seg.cells.size(); ++i)
    {
        const AbacusCell &c = seg.cells[i];
        seg.usedSites += c.widthSites;

        if (!c.m) continue;
        c.m->coor.x = (float)(seg.origin + (double)c.xSite * seg.step);
        c.m->coor.y = (float)seg.y;
        c.m->center.x = c.m->coor.x + 0.5f * c.m->width;
        c.m->center.y = c.m->coor.y + 0.5f * c.m->height;
    }
}

} // namespace PLACEMENT
