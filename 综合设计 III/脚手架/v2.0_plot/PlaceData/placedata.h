#ifndef PLACEDATA_H
#define PLACEDATA_H
#include "objects.h"

/**
 * BookShelf 电路解析结果的汇总容器。
 *
 * 约定：Nodes 只放**可移动**单元，Terminals 只放固定终端，
 * 两者加起来才是 .nodes 里的总对象数（moduleCount）。
 */
class PlaceData
{
public:
    PlaceData()
    {
        chipRegion = CRect();
        chipRegion.ll = POS_2D(100,100);
        chipRegion.ur = POS_2D(1300,1900);
        InitStat();
    }

    /** 复位各项统计量，解析前调用 */
    void InitStat()
    {
        moduleCount   = 0;
        MacroCount    = 0;
        netCount      = 0;
        pinCount      = 0;
        numRows       = 0;
        maxNetDegree  = 0;

        cellArea          = 0.0;
        movableArea       = 0.0;
        fixedArea         = 0.0;
        fixedAreaInCore   = 0.0;

        for (int i = 0; i < 5; i++) netDegreeHist[i] = 0;
    }

    int moduleCount;      // .nodes 里的对象总数（可移动 + 终端）
    int MacroCount;       // 宏单元数
    int netCount;         // 网络数
    int pinCount;         // 引脚数
    int numRows;          // .scl 里的 NumRows
    int maxNetDegree;     // 所有网络中最大的度数

    // 面积一律用 double：单个 Module::area 是 float，
    // 但几十万个 float 累加会丢精度，算不准 37286292 这种大数
    double cellArea;          // 可移动单元面积和
    double movableArea;       // 同上（没有宏单元时二者相等）
    double fixedArea;         // 固定终端面积和
    double fixedAreaInCore;   // 固定终端落在核心区域内的那部分面积

    // 网络度数直方图，下标依次为：1 / 2 / 3-10 / 11-100 / >100
    long long netDegreeHist[5];

    CRect chipRegion;             // 核心布局区域，由 .scl 算出

    vector<Module *> Nodes;       // 可移动单元
    vector<Module *> Terminals;   // 固定终端
    vector<Pin *> Pins;           // 全部引脚
    vector<Net *> Nets;           // 全部网络
    vector<SiteRow> SiteRows;     // 全部行

    // --- 以下由 ReadAUXFile 填充，用于拼出其余文件的完整路径 ---
    string auxDir;                // .aux 所在目录，带结尾分隔符
    string nodesName, netsName, wtsName, plName, sclName;

    map<string, Module *> moduleMap;   // 单元名 -> Module*，解析 .nets / .pl 时靠它反查
};
#endif
