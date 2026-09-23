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
// 默认执行路径必须保持与课堂测试1 参考输出逐字节一致（见 课堂测试/verify.sh）。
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
}
#endif