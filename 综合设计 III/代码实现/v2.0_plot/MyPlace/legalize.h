#ifndef LEGALIZE_H
#define LEGALIZE_H

#include "abacus.h"
#include "placedata.h"

#include <vector>

// ===========================================================================
// 任务7：布局合法化（Abacus）
//
// 输入是任务4/5 产生的连续布局（允许重叠、不在行上）。
// 输出是就地修改后的 PlaceData：
//   - 所有可移动单元（db.Nodes 中 !isFixed）落到某个 SiteRow 上；
//   - x 对齐到该行的 site 网格；
//   - 可移动单元之间、可移动单元与固定终端之间零重叠；
//   - 固定终端与 db.Nodes 中 isFixed 的单元完全不动。
//
// 行的可用区间会先扣掉固定终端的 x 投影，切成若干「自由段」；
// 单元只能放进某个自由段，不能跨过障碍物。
// ===========================================================================

namespace PLACEMENT
{

struct LegalizeOptions
{
    LegalizeOptions()
        : rowWindow(8), segmentsPerRow(4), yWeight(1.0),
          checkBefore(true), trace(false) {}

    int    rowWindow;       // 候选行：最近行上下各多少行
    int    segmentsPerRow;  // 每行最多试探多少个自由段
    double yWeight;         // cost 中 y 位移的权重
    bool   checkBefore;     // 是否统计合法化前的重叠（较慢，但实验需要）
    bool   trace;           // 打印分段/候选统计
};

/** 当前布局的合法性指标（不修改布局）。 */
struct LayoutMetrics
{
    LayoutMetrics()
        : rowAlignmentPct(0.0), siteAlignmentPct(0.0), outOfCore(0),
          overlapPairs(0), overlapArea(0.0),
          fixedOverlapPairs(0), fixedOverlapArea(0.0) {}

    double    rowAlignmentPct;   // 行对齐率（0..100）
    double    siteAlignmentPct;  // site 对齐率（0..100）
    int       outOfCore;         // 越界可移动单元数
    long long overlapPairs;      // 可移动–可移动重叠对数
    double    overlapArea;       // 逐对交叠面积之和
    long long fixedOverlapPairs; // 可移动–固定重叠对数
    double    fixedOverlapArea;  // 逐对交叠面积之和
};

struct LegalizeResult
{
    LegalizeResult()
        : cells(0), rows(0), segments(0), candidateTrials(0),
          unplaced(0), unsupported(0),
          hpwlBefore(0.0), hpwlAfter(0.0), hpwlDeltaPct(0.0),
          displacementL1(0.0), displacementL2(0.0),
          displacementMax(0.0), seconds(0.0) {}

    int cells;            // 可移动单元数
    int rows;             // SiteRow 数
    int segments;         // 自由段数
    int candidateTrials;  // 试探插入次数
    int unplaced;         // 放不下的单元数（验收要求 0）
    int unsupported;      // 高度大于行高的单元数（本数据 0）

    double hpwlBefore;
    double hpwlAfter;
    double hpwlDeltaPct;

    LayoutMetrics before; // checkBefore 为 true 时才扫描
    LayoutMetrics after;

    double displacementL1;
    double displacementL2;
    double displacementMax;

    double seconds;
};

/** 行的几何信息 + 它在 model.segments 里的连续区间。 */
struct LegalizeRowInfo
{
    LegalizeRowInfo()
        : y(0.0), height(0.0), origin(0.0), endX(0.0), step(1.0),
          firstSegment(0), segmentCount(0) {}

    double y;
    double height;
    double origin;
    double endX;
    double step;
    int    firstSegment;   // 该行第一个自由段在 segments 中的下标
    int    segmentCount;   // 该行自由段数
};

struct LegalizeModel
{
    LegalizeModel() {}

    std::vector<LegalizeRowInfo> rows;   // 按 y 升序
    std::vector<AbacusSegment>  segments;
};

/**
 * 建行/自由段模型，供 legalize() 与单元测试复用。
 *
 * 障碍物 = db.Terminals ∪ {m ∈ db.Nodes | m->isFixed}。
 * 每行扣掉障碍物的 x 投影后，剩余区间再对齐到 site 网格。
 */
void buildLegalizeModel(const PlaceData &db, LegalizeModel &model);

/** 扫描当前布局，返回行对齐/重叠等指标。 */
LayoutMetrics measureLayout(const PlaceData &db);

/**
 * Abacus 合法化主入口。
 *
 * @return 0 成功；1 存在 unplaced / 重叠 / 越界 / 对齐失败。
 *         HPWL 变化不参与返回码，由实验报告判断。
 */
int legalize(PlaceData &db, const LegalizeOptions &opt, LegalizeResult &res);

} // namespace PLACEMENT

#endif
