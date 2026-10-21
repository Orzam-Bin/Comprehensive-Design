#include "myplace.h"
#include "bookshelf.h"      // ORIENTATION 枚举（写 .pl 时要把朝向编码还原成记号）
#include <random>
#include <cstdio>
#include <iomanip>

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
    assert(pin && pin->module);
    POS_2D pos;
    pos.x = pin->module->center.x + pin->offset.x;
    pos.y = pin->module->center.y + pin->offset.y;
    return pos;
}

// ---------------------------------------------------------------------------
// 阶段 A-2：单个网络的 HPWL
// ---------------------------------------------------------------------------
double calcNetHPWL(const Net *net)
{
    assert(net);

    // 至少要有两个有效引脚才谈得上跨度。
    // 注意 pin->module 可能为空：.nets 里出现未知单元名时解析器会把 module 置 NULL
    // 并往 stderr 打警告，那种引脚不参与几何计算。
    double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    int valid = 0;

    for (size_t i = 0; i < net->netPins.size(); i++)
    {
        const Pin *pin = net->netPins[i];
        if (!pin || !pin->module) continue;

        POS_2D p = pinAbsPos(pin);
        if (valid == 0)
        {
            minX = maxX = p.x;
            minY = maxY = p.y;
        }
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

// ---------------------------------------------------------------------------
// 阶段 A-3：全设计总 HPWL
// ---------------------------------------------------------------------------
double calcTotalHPWL(const PlaceData &db)
{
    // 全量重算：adaptec1 约 94 万次引脚访问，实测远低于 10ms，
    // 因此不做增量更新——省下的时间换不来增量版本的状态一致性风险。
    double total = 0.0;
    for (size_t i = 0; i < db.Nets.size(); i++)
        total += calcNetHPWL(db.Nets[i]);
    return total;
}

// ---------------------------------------------------------------------------
// 阶段 B：随机布局
// ---------------------------------------------------------------------------
void randomPlacement(PlaceData &db, unsigned seed)
{
    // 固定种子的 mt19937：实验必须可复现，不能用 rand()
    mt19937 gen(seed);
    uniform_real_distribution<float> uni(0.0f, 1.0f);

    const float llx = db.chipRegion.ll.x, lly = db.chipRegion.ll.y;
    const float urx = db.chipRegion.ur.x, ury = db.chipRegion.ur.y;

    for (size_t i = 0; i < db.Nodes.size(); i++)
    {
        Module *m = db.Nodes[i];
        if (m->isFixed) continue;      // .pl 里标了 /FIXED 的单元不动

        // 合法区间：单元整体落在区域内 ⇒ coor ∈ [ll, ur - size]
        float maxX = urx - m->width;
        float maxY = ury - m->height;

        // 单元比区域还宽/高时上界会小于下界，此时直接贴左/下边，
        // 不能构造非法区间（uniform_real_distribution 的 UB）
        float x = (maxX <= llx) ? llx : llx + uni(gen) * (maxX - llx);
        float y = (maxY <= lly) ? lly : lly + uni(gen) * (maxY - lly);

        m->coor.x = x;
        m->coor.y = y;
        // coor 改了必须同步 center，否则 HPWL 会用到过期中心
        m->center.x = x + 0.5f * m->width;
        m->center.y = y + 0.5f * m->height;
    }
}

// ---------------------------------------------------------------------------
// 几何自检：落在核心区域外的可移动单元数
// ---------------------------------------------------------------------------
int countOutOfCore(const PlaceData &db)
{
    const float llx = db.chipRegion.ll.x, lly = db.chipRegion.ll.y;
    const float urx = db.chipRegion.ur.x, ury = db.chipRegion.ur.y;

    int bad = 0;
    for (size_t i = 0; i < db.Nodes.size(); i++)
    {
        Module *m = db.Nodes[i];
        if (m->isFixed) continue;
        // 一点点浮点余量：写入 .pl 再读回来会有舍入
        const float eps = 1e-3f;
        if (m->coor.x < llx - eps || m->coor.y < lly - eps ||
            m->coor.x + m->width  > urx + eps ||
            m->coor.y + m->height > ury + eps)
            bad++;
    }
    return bad;
}

// ---------------------------------------------------------------------------
// 输出 .pl
// ---------------------------------------------------------------------------
namespace
{
    /** 朝向数值编码 -> .pl 里的记号，与 bookshelf.h 的 ORIENTATION 一一对应 */
    const char *orientName(float code)
    {
        switch ((int)(code + 0.5f))
        {
            case ORIENT_N:  return "N";
            case ORIENT_S:  return "S";
            case ORIENT_E:  return "E";
            case ORIENT_W:  return "W";
            case ORIENT_FN: return "FN";
            case ORIENT_FS: return "FS";
            case ORIENT_FE: return "FE";
            case ORIENT_FW: return "FW";
            default:        return "N";
        }
    }
}

int savePlacement(const PlaceData &db, const string &path)
{
    ofstream fout(path.c_str());
    if (!fout)
    {
        cerr << "[error] cannot write pl file: " << path << endl;
        return -1;
    }

    fout << "UCLA pl 1.0\n";
    fout << "# written by myplace (task4)\n\n";

    // 默认 6 位有效数字对 5805.12 这种坐标只剩 0.01 的分辨率，
    // 会让「写出再读回」产生 1e-3 量级的偏差。提到 9 位有效数字，
    // 使输出不再是精度瓶颈（Module::center 是 float，本身约 5e-4）。
    fout << setprecision(9);

    // 可移动单元与终端都写出来，位置都用左下角，与输入 .pl 的语义一致。
    // db.Nodes 里也可能有 isFixed 的普通单元（输入 .pl 标了 /FIXED）；
    // 必须原样写回 /FIXED，否则「读入 → 合法化 → 保存」会把它变成可移动。
    for (size_t i = 0; i < db.Nodes.size(); i++)
    {
        Module *m = db.Nodes[i];
        fout << m->name << "\t" << m->coor.x << "\t" << m->coor.y
             << "\t:\t" << orientName(m->orientation);
        if (m->isFixed) fout << "\t/FIXED";
        fout << "\n";
    }
    for (size_t i = 0; i < db.Terminals.size(); i++)
    {
        Module *m = db.Terminals[i];
        fout << m->name << "\t" << m->coor.x << "\t" << m->coor.y
             << "\t:\t" << orientName(m->orientation) << "\t/FIXED\n";
    }

    fout.close();
    return 0;
}

} // namespace PLACEMENT
