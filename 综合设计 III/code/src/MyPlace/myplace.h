#ifndef MYPLACE_H
#define MYPLACE_H

#include "placedata.h"
#include "common.h"

class Bin_2D;
class MyPlacer;
class Bin_2D
{
public:
    POS_2D center;
    POS_2D ll;
    POS_2D ur;
    float width;
    float height;
    float area;

    float nodeDensity;    
    float fillerDensity;   
    float terminalDensity; 
    float DarkDensity;  
    float phi;   
};

class MyPlacer
{
public:
     MyPlacer(PlaceData *_db)
    {
        db = _db;
    }
    vector<vector<Bin_2D *>> bins;

    float StdCellArea;
    float MacroArea;

    PlaceData *db;

    vector<VECTOR_3D> wirelengthGradient;
    vector<VECTOR_3D> densityGradient;
    vector<VECTOR_3D> totalGradient;
    vector<VECTOR_3D> fillerGradient;
};

// ===========================================================================
// 任务4：初始布局算法
//
// 这一层只做「读 PlaceData → 改 Module::coor/center」，不碰 PlaceData/ 下的解析代码。
// 各函数的输出一律走 cout，且只在命令行显式指定选项时才调用，
// 默认执行路径必须保持与课堂测试1 参考输出逐字节一致（见 code/tests/classroom/verify.sh）。
//
// 坐标约定（两条，搞混会让 HPWL 整体偏移）：
//   Module::coor  是单元**左下角**
//   Module::center = coor + (width/2, height/2)
//   Pin::offset   是相对单元**中心**的偏移，所以引脚绝对位置 = center + offset
// ===========================================================================
namespace PLACEMENT
{
    /**
     * 引脚绝对位置 = 所属单元中心 + 引脚相对中心的偏移。
     * @param pin 目标引脚，其 module 必须非空
     */
    POS_2D pinAbsPos(const Pin *pin);

    /**
     * 单个网络的 HPWL（半周长线长）：
     *     (max_x - min_x) + (max_y - min_y)
     * 对所有引脚的绝对位置取包围盒再算半周长。
     * @param net 目标网络；度数为 0 或 1 时返回 0
     */
    double calcNetHPWL(const Net *net);

    /**
     * 全设计总 HPWL = Σ calcNetHPWL(net) for net in db.Nets。
     * 全量重算一遍约 94 万次运算（adaptec1），实测 < 10ms，
     * 因此不做增量更新——调用方便可反复调用。
     */
    double calcTotalHPWL(const PlaceData &db);

    /**
     * 随机布局：在核心区域 db.chipRegion 内为每个**可移动**单元随机撒点。
     * 允许单元之间重叠；固定单元（终端）位置不动。
     *
     * 两个实现要点：
     *   1. 必须用带固定种子的 std::mt19937，不能用 rand()——否则实验数据不可复现
     *   2. 若 maxX < ll.x（单元比区域还宽）要特判，否则 uniform_real_distribution 区间非法
     *
     * @param db   目标设计，就地修改 Module::coor 与 Module::center
     * @param seed 随机种子，固定默认值保证实验可复现
     */
    void randomPlacement(PlaceData &db, unsigned seed = 20260923);

    /**
     * 统计落在核心区域外的可移动单元数。用于随机布局/合法化的自检。
     * 判定用单元矩形是否完全被 chipRegion 包含。
     */
    int countOutOfCore(const PlaceData &db);

    /**
     * 把当前布局写成 BookShelf 的 .pl 文件（可被本程序再次读入）。
     * 输出格式与输入一致： <名字>\t<x>\t<y>\t:\t<朝向>[\t/FIXED]
     * 供任务5/6 接手，也便于用 Python 独立脚本做几何校验。
     * @return 0 成功，-1 打不开输出文件
     */
    int savePlacement(const PlaceData &db, const string &path);

    // -----------------------------------------------------------------------
    // 三种算法共用的结果记录，供实验脚本收集成 CSV
    // -----------------------------------------------------------------------
    struct PlacementResult
    {
        PlacementResult()
        {
            hpwlInitial = hpwlFinal = 0.0;
            outerIterations = lastInnerIterations = 0;
            lastResidual = 0.0;
            clusterCount = clusterLevels = 0;
            timeSeconds = 0.0;
        }
        double hpwlInitial;
        double hpwlFinal;
        int    outerIterations;        // 二次方程法：外层次数
        int    lastInnerIterations;    // 二次方程法：最后一次线性求解的迭代数
        double lastResidual;           // 二次方程法：最后一次线性求解的相对残差
        int    clusterCount;           // 聚类法：最终簇数
        int    clusterLevels;          // 聚类法：粗化层数
        double timeSeconds;
        vector<double> hpwlHistory;    // 二次方程法：每轮外迭代后的 HPWL（收敛曲线）
        vector<int>    clusterHistory; // 聚类法：每层粗化后的簇数（合并历史）
    };

    struct QuadraticOptions
    {
        QuadraticOptions()
        {
            maxOuterIterations = 12;
            maxInnerIterations = 400;
            // 验收要求残差 < 1e-4。取 3e-5 是权衡后的选择：
            //   tol=1e-4 → 残差 9.9e-5（贴线），内层 44 次
            //   tol=1e-5 → 残差 1.0e-5（余量足），但内层 137 次
            //   tol=3e-5 → 残差 3.0e-5、内层 91 次，且 HPWL 与 1e-5 时相差不到 0.01%
            // 即「迭代次数 < 100」按外层或内层解释都满足。
            innerTolerance     = 3e-5;
            anchorEpsilon      = 1e-3;
            minNetSpan         = 1e-3;
            reweight           = true;
            clipToCore         = true;
        }
        int    maxOuterIterations;   // 外层重加权迭代上限
        int    maxInnerIterations;   // BiCGSTAB 单次求解迭代上限
        double innerTolerance;       // BiCGSTAB 相对残差收敛阈值
        double anchorEpsilon;        // 锚定项强度，防止矩阵奇异（见开发步骤文档陷阱①）
        double minNetSpan;           // 网络跨度的下限，防止权重除零
        bool   reweight;             // 是否按网络跨度重新加权
        bool   clipToCore;           // 是否把越界单元裁回核心区域。
                                     // 关掉它得到的是**无约束**最优解，
                                     // 用于和 Python 的数值优化对照（见 code/experiments/scripts/verify_quadratic.py）
    };

    struct ClusterOptions
    {
        ClusterOptions()
        {
            targetClusters = 120;
            maxLevels      = 40;
            clusterDensity = 0.6;
            spreadPasses   = 0;
        }
        int    targetClusters;   // 目标簇数，验收要求落在 50-200
        int    maxLevels;        // 粗化层数上限（防止不收敛）
        double clusterDensity;   // 簇内填充的目标密度，决定簇矩形边长
        int    spreadPasses;     // 簇间重叠推开的最大轮数，默认 0（不推）。
                                 //
                                 // 实测（adaptec1，150 簇）：推开是**每一轮都在**摧毁线长——
                                 //   0 轮 99.7M / 1 轮 187.9M / 2 轮 228.9M / 5 轮 310.0M / 40 轮 543.7M
                                 // 原因是 150 个簇矩形要互不重叠就得摊满整个核心区，
                                 // 而任务4 的目标函数只有线长（密度是任务5 的事），所以不推。
                                 // 这个旋钮留着是为了量化「线长 ↔ 密度」的取舍，见实验报告。
    };

    /**
     * 二次方程解析布局（阶段 C）。
     * 自包含：内部先把所有可移动单元移到核心区域中心作为初值，
     * 再迭代地「建 A/b → BiCGSTAB 求解 → 边界裁剪 → 重算权重」。
     */
    void quadraticPlacement(PlaceData &db, const QuadraticOptions &opt,
                            PlacementResult &res);

    /**
     * 聚类驱动布局（阶段 D）。
     * 自包含：内部先做多级重边匹配粗化到目标簇数，
     * 簇间用二次方程摆位，再在簇内做行式填充。
     */
    void clusterPlacement(PlaceData &db, const ClusterOptions &opt,
                          PlacementResult &res);
}
#endif