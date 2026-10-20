#ifndef PLOT_RENDER_H
#define PLOT_RENDER_H

#include "plot.h"

namespace PLOT
{

struct RenderStats
{
    RenderStats() : nodesDrawn(0), terminalsDrawn(0), macrosDrawn(0),
                    rowsDrawn(0), netsDrawn(0) {}

    int nodesDrawn;       // 标准单元
    int terminalsDrawn;
    int macrosDrawn;
    int rowsDrawn;
    int netsDrawn;
};

/**
 * 在给定变换下绘制并保存整幅图。
 * 这个函数是唯一接触 CImg 的地方，便于把图像库与布局逻辑隔开。
 */
int renderPlacement(const PlaceData &db, const Transform &tf,
                    const PlotOptions &opt, const std::string &path,
                    RenderStats *stats);

/**
 * 密度热力图的色阶：0 浅蓝灰 -> 0.5 黄 -> 1 红。
 * 单独暴露给测试，避免用“像素看起来对”来猜色阶。
 */
void densityColor(double t, unsigned char out[3]);

} // namespace PLOT

#endif
