#include "wirelength.h"

#include <cassert>
#include <limits>

// ===========================================================================
// 任务5 阶段 #8：LSE 平滑线长与解析梯度
//
// 为什么不用任务4 的精确 HPWL 直接做梯度：
//   max/min 不可导，梯度会在引脚交换时跳变。LSE 用一个可导的 softmax
//   近似 max/min，γ 控制平滑程度。γ 越小越接近真实 HPWL。
//
// 注意：指引里的 γ 公式是针对 ePlace 的加权平均（WA）线长模型写的，
// 不能直接套到 LSE 上（代入后 γ 会比线长跨度还大，LSE 会退化成平均值）。
// 这里改用「与 Bin 宽度成比例」的 γ，并在实验里做敏感性分析。
// ===========================================================================

namespace PLACEMENT
{

namespace
{

struct NetPinPos
{
    double x;
    double y;
    int    slot;      // db.Nodes 下标；固定终端为 -1
};

double lseNetFromPins(const vector<NetPinPos> &pins, double gamma)
{
    if (pins.size() < 2) return 0.0;

    double maxX = -1e300, minX = 1e300;
    double maxY = -1e300, minY = 1e300;
    for (size_t i = 0; i < pins.size(); ++i)
    {
        maxX = max(maxX, pins[i].x);
        minX = min(minX, pins[i].x);
        maxY = max(maxY, pins[i].y);
        minY = min(minY, pins[i].y);
    }

    double sx = 0.0, snx = 0.0, sy = 0.0, sny = 0.0;
    for (size_t i = 0; i < pins.size(); ++i)
    {
        sx  += exp((pins[i].x - maxX) / gamma);
        snx += exp((minX - pins[i].x) / gamma);
        sy  += exp((pins[i].y - maxY) / gamma);
        sny += exp((minY - pins[i].y) / gamma);
    }

    const double wlX = (maxX - minX) + gamma * (log(sx) + log(snx));
    const double wlY = (maxY - minY) + gamma * (log(sy) + log(sny));
    return wlX + wlY;
}

} // anonymous namespace

double lseNetHPWL(const Net *net, double gamma)
{
    if (!net || gamma <= 0.0) return 0.0;

    vector<NetPinPos> pins;
    pins.reserve(net->netPins.size());

    for (size_t i = 0; i < net->netPins.size(); ++i)
    {
        const Pin *pin = net->netPins[i];
        if (!pin || !pin->module) continue;
        NetPinPos p;
        p.x = (double)pin->module->center.x + pin->offset.x;
        p.y = (double)pin->module->center.y + pin->offset.y;
        p.slot = -1;
        pins.push_back(p);
    }

    return lseNetFromPins(pins, gamma);
}

double lseTotalHPWL(const PlaceData &db, double gamma)
{
    double total = 0.0;
    for (size_t i = 0; i < db.Nets.size(); ++i)
        total += lseNetHPWL(db.Nets[i], gamma);
    return total;
}

void lseWirelengthGradient(const PlaceData &db,
                           const vector<POS_2D> &cellCenters,
                           double gamma,
                           vector<double> &gx,
                           vector<double> &gy)
{
    const size_t movableCount = db.Nodes.size();
    gx.assign(movableCount, 0.0);
    gy.assign(movableCount, 0.0);
    if (gamma <= 0.0) return;

    // Module::idx -> db.Nodes 下标；终端不在表里，保持 -1
    vector<int> slot(db.moduleCount, -1);
    for (size_t i = 0; i < movableCount; ++i)
    {
        const int idx = db.Nodes[i]->idx;
        if (idx >= 0 && idx < (int)slot.size()) slot[idx] = (int)i;
    }

    vector<NetPinPos> pins;
    vector<double> weightX, weightY;

    for (size_t e = 0; e < db.Nets.size(); ++e)
    {
        const Net *net = db.Nets[e];
        pins.clear();

        for (size_t i = 0; i < net->netPins.size(); ++i)
        {
            const Pin *pin = net->netPins[i];
            if (!pin || !pin->module) continue;

            const Module *m = pin->module;
            int s = -1;
            if (m->idx >= 0 && m->idx < (int)slot.size()) s = slot[m->idx];

            NetPinPos p;
            if (s >= 0)
            {
                p.x = (double)cellCenters[s].x + pin->offset.x;
                p.y = (double)cellCenters[s].y + pin->offset.y;
            }
            else
            {
                p.x = (double)m->center.x + pin->offset.x;
                p.y = (double)m->center.y + pin->offset.y;
            }
            p.slot = s;
            pins.push_back(p);
        }

        if (pins.size() < 2) continue;

        double maxX = -1e300, minX = 1e300;
        double maxY = -1e300, minY = 1e300;
        for (size_t i = 0; i < pins.size(); ++i)
        {
            maxX = max(maxX, pins[i].x);
            minX = min(minX, pins[i].x);
            maxY = max(maxY, pins[i].y);
            minY = min(minY, pins[i].y);
        }

        double sx = 0.0, snx = 0.0, sy = 0.0, sny = 0.0;
        for (size_t i = 0; i < pins.size(); ++i)
        {
            sx  += exp((pins[i].x - maxX) / gamma);
            snx += exp((minX - pins[i].x) / gamma);
            sy  += exp((pins[i].y - maxY) / gamma);
            sny += exp((minY - pins[i].y) / gamma);
        }

        // ∂WL/∂x_i = softmax(max) - softmax(min)
        for (size_t i = 0; i < pins.size(); ++i)
        {
            if (pins[i].slot < 0) continue;      // 固定终端不产生未知量梯度

            const double wxPlus  = exp((pins[i].x - maxX) / gamma) / sx;
            const double wxMinus = exp((minX - pins[i].x) / gamma) / snx;
            const double wyPlus  = exp((pins[i].y - maxY) / gamma) / sy;
            const double wyMinus = exp((minY - pins[i].y) / gamma) / sny;

            gx[pins[i].slot] += wxPlus - wxMinus;
            gy[pins[i].slot] += wyPlus - wyMinus;
        }
    }
}

} // namespace PLACEMENT
