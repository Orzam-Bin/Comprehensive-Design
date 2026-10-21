#ifndef ABACUS_H
#define ABACUS_H

#include "objects.h"

#include <vector>

// ===========================================================================
// 任务7：Abacus 行内二次优化
//
// 坐标约定（与任务4/5 一致）：
//   Module::coor 是左下角；合法化后 coor.y = 行底边。
//   AbacusSegment 内部用「site 单位」：
//       u = (x - origin) / step
//   单元左边界只能落在整数 u 上，因此 site 对齐是算法的自然结果，
//   不需要在每次移动后再四舍五入。
//
// cells 必须按 targetX 升序排列（不是按当前 xSite）。
// ===========================================================================

namespace PLACEMENT
{

/** 一个待合法化的单元在某个自由段里的快照。 */
struct AbacusCell
{
    AbacusCell()
        : m(NULL), targetX(0.0), widthSites(0), xSite(0) {}

    AbacusCell(Module *_m, double _targetX, int _widthSites)
        : m(_m), targetX(_targetX), widthSites(_widthSites), xSite(0) {}

    Module *m;          // 对应 PlaceData::Nodes 里的单元（非空）
    double  targetX;    // 合法化前的 coor.x（设计单位）
    int     widthSites; // ceil(width / step)，见 legalize.cpp 的说明
    int     xSite;      // 合法左边界（site 单位，相对 origin）
};

/**
 * 一个自由段（行的可用子区间）。
 *
 * 行的完整区间被固定终端切成若干段；每个段独立做 Abacus。
 * origin/step 来自 SiteRow，loSite/hiSite 已经对齐到 site 网格。
 */
struct AbacusSegment
{
    AbacusSegment()
        : rowIndex(-1), y(0.0), height(0.0), origin(0.0), step(1.0),
          loSite(0), hiSite(0), usedSites(0), cost(0.0) {}

    int    rowIndex;    // 所属 SiteRow 的下标（调试用）
    double y;           // 行底边 = SiteRow::bottom
    double height;      // 行高
    double origin;      // SiteRow::start.x
    double step;        // SiteRow::step
    int    loSite;      // 段左端（site 单位）
    int    hiSite;      // 段右端（site 单位）
    int    usedSites;   // 已放置单元的 widthSites 之和
    double cost;        // Σ(xLegal - targetX)²（设计单位）
    std::vector<AbacusCell> cells;   // 按 targetX 升序

    /** 段长（site 数）。 */
    int lengthSites() const { return hiSite - loSite; }
};

/**
 * 对一段内按 targetX 升序的单元做 clump 扫描。
 *
 * 结果写回每个 cell.xSite；返回 false 表示总宽超过段长（不可行），
 * 此时 outCost 无意义。成功时 *outCost = Σ(xLegal - targetX)²。
 */
bool sweepSegment(const AbacusSegment &seg,
                  std::vector<AbacusCell> &cells,
                  double *outCost);

/** sweep 的内部 clump 快照。放在头文件里是为了让引擎复用缓冲区。 */
struct AbacusClump
{
    AbacusClump()
        : first(0), last(0), width(0), count(0), sumTarget(0.0), x(0) {}

    int    first;      // cells 下标
    int    last;
    int    width;      // site 数
    int    count;      // 单元数
    double sumTarget;  // Σ(targetU - offset)，optimal x = sumTarget / count
    int    x;          // 合法左边界（site 单位）
};

/**
 * 复用缓冲区的试探/提交引擎。
 *
 * trial() 不修改 seg；commit() 会把单元插入 seg.cells 并写回 Module
 * 的 coor/center。两者都调用同一个 sweep，保证「试探看到的
 * 位置」与「提交后的位置」一致。
 */
class AbacusEngine
{
public:
    AbacusEngine() : trials_(0) {}

    /**
     * 试探把 cell 插入 seg 后的最小位移代价。
     * @param outCost 成功时给出整段的新代价（不是增量）
     * @return false 表示段内总宽不够
     */
    bool trial(const AbacusSegment &seg, const AbacusCell &cell, double *outCost);

    /** 提交插入，并同步段内所有单元的 Module 坐标。 */
    void commit(AbacusSegment &seg, const AbacusCell &cell);

    int trials() const { return trials_; }

private:
    std::vector<AbacusCell>  scratch_;
    std::vector<AbacusClump> clumps_;
    int trials_;
};

} // namespace PLACEMENT

#endif
