#include "myplace.h"
#include <random>
#include <cstdio>

// ===========================================================================
// 任务4 阶段 A：HPWL 计算模块
//
// HPWL（Half-Perimeter Wirelength，半周长线长）是布局质量的主指标：
//   对单个网络，把所有引脚的绝对位置包进一个最小矩形，取半周长
//       HPWL(net) = (max_x - min_x) + (max_y - min_y)
//   全设计总线长 = 所有网络的 HPWL 之和
//
// 坐标约定（见 myplace.h 的说明）：
//   引脚绝对位置 = Module::center + Pin::offset
//   其中 Module::center = Module::coor + (width/2, height/2)
// ===========================================================================

namespace PLACEMENT
{

// ---------------------------------------------------------------------------
// 阶段 A-1：引脚绝对位置
// ---------------------------------------------------------------------------
POS_2D pinAbsPos(const Pin *pin)
{
    // TODO(阶段A)：返回该引脚的绝对坐标。
    //   提示：Module::center 已经是中心坐标，直接加上 Pin::offset 即可。
    //   注意 pin->module 可能为空（.nets 里出现未知单元名时解析器会走 cerr 警告），
    //   这里 assert 一下即可，不必做容错分支。
    assert(pin && pin->module);
    POS_2D pos;
    return pos; // TODO(阶段A)：替换成正确结果
}

// ---------------------------------------------------------------------------
// 阶段 A-2：单个网络的 HPWL
// ---------------------------------------------------------------------------
double calcNetHPWL(const Net *net)
{
    // TODO(阶段A)：实现单网络 HPWL。
    //   步骤：
    //     1. 度数 0 或 1 的网络直接返回 0（无跨度）
    //     2. 用第一个引脚的绝对位置初始化 min_x/max_x/min_y/max_y
    //     3. 遍历剩余引脚，更新四个极值
    //     4. 返回 (max_x - min_x) + (max_y - min_y)
    //
    //   自检（thin1 的 n58885，度 2）：手算结果应能与程序输出对上。
    //   注意：引脚偏移相对的是**中心**，不是左下角。
    assert(net);
    (void)net;
    return 0.0; // TODO(阶段A)
}

// ---------------------------------------------------------------------------
// 阶段 A-3：全设计总 HPWL
// ---------------------------------------------------------------------------
double calcTotalHPWL(const PlaceData &db)
{
    // TODO(阶段A)：遍历 db.Nets 累加 calcNetHPWL。
    //   不要试图做增量更新——全量重算 adaptec1 只需约 94 万次运算（<10ms），
    //   增量版本会引入状态一致性的 bug 风险，不划算。
    //
    //   同样**不要**把结果打印到 cout：默认执行路径必须与课堂测试1 参考输出
    //   逐字节一致（见 课堂测试/verify.sh），需要输出时由 main 里的 --hpwl 选项负责。
    double total = 0.0;
    (void)db;
    return total; // TODO(阶段A)
}

// ---------------------------------------------------------------------------
// 阶段 B：随机布局
// ---------------------------------------------------------------------------
void randomPlacement(PlaceData &db, unsigned seed)
{
    // TODO(阶段B)：在 db.chipRegion 内为每个可移动单元随机撒点。
    //
    //   要点：
    //     1. 用带固定种子的 std::mt19937（如 std::mt19937 gen(seed);），
    //        配合 std::uniform_real_distribution<float>。禁止用 rand()，
    //        否则实验结果不可复现，报告里的数据没法回放。
    //     2. 只动 db.Nodes（可移动单元），db.Terminals 的位置保持不动。
    //     3. 合法区间：coor.x ∈ [chipRegion.ll.x, chipRegion.ur.x - width]，
    //        y 方向同理。若上界小于下界（单元比区域还宽/高），
    //        直接把它贴到 ll 侧，不要构造非法的分布区间。
    //     4. 改完 coor 后必须同步 center = coor + (width/2, height/2)，
    //        否则 HPWL 会用到过期的 center。
    //
    //   自检：布局后断言所有可移动单元都落在 chipRegion 内（含等号）。
    (void)db;
    (void)seed;
}

} // namespace PLACEMENT
