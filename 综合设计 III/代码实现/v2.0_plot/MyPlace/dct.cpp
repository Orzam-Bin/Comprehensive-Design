#include "dct.h"

#include <fftw3.h>

#include <cassert>
#include <cstring>

// ===========================================================================
// 任务5 阶段 #6：FFTW3 DCT 封装
//
// 只做两件事：创建/复用一个二维 DCT-II 与 DCT-III 计划，以及把输入拷进
// FFTW 的缓冲区。归一化只在 inverse 里做一次，保证
//     inverse(forward(x)) == x
// 这样上层（泊松求解）不需要记住 FFTW 的尺度因子。
// ===========================================================================

namespace PLACEMENT
{

Dct2D::Dct2D(int nx, int ny)
    : nx_(nx), ny_(ny),
      bufIn_(NULL), bufOut_(NULL),
      planForward_(NULL), planInverse_(NULL)
{
    assert(nx > 0 && ny > 0);

    const size_t n = size();
    bufIn_  = (double *)fftw_malloc(sizeof(double) * n);
    bufOut_ = (double *)fftw_malloc(sizeof(double) * n);
    assert(bufIn_ && bufOut_);

    planForward_ = fftw_plan_r2r_2d(
        nx_, ny_, bufIn_, bufOut_,
        FFTW_REDFT10, FFTW_REDFT10, FFTW_ESTIMATE);
    planInverse_ = fftw_plan_r2r_2d(
        nx_, ny_, bufIn_, bufOut_,
        FFTW_REDFT01, FFTW_REDFT01, FFTW_ESTIMATE);

    assert(planForward_ && planInverse_);
}

Dct2D::~Dct2D()
{
    if (planForward_) fftw_destroy_plan(planForward_);
    if (planInverse_) fftw_destroy_plan(planInverse_);
    if (bufIn_)  fftw_free(bufIn_);
    if (bufOut_) fftw_free(bufOut_);

    // FFTW 的全局清理不是必须的（进程退出会回收），这里也留着，
    // 但只有最后一个 Dct2D 析构时才真正有意义；不调用也不会泄漏计划之外的东西。
}

void Dct2D::forward(const std::vector<double> &in, std::vector<double> &out)
{
    execute(in, out, false);
}

void Dct2D::inverse(const std::vector<double> &in, std::vector<double> &out)
{
    execute(in, out, true);
}

void Dct2D::execute(const std::vector<double> &in, std::vector<double> &out,
                    bool inverseTransform)
{
    assert(in.size() == size());
    assert(out.size() == size());

    // 先把输入拷进 FFTW 缓冲区：这样 in == out 时也安全。
    memcpy(bufIn_, in.data(), sizeof(double) * size());

    if (inverseTransform)
    {
        fftw_execute(planInverse_);
        // REDFT01(REDFT10(x)) = 4*nx*ny*x（二维时每个维度贡献 2N）
        const double norm = 4.0 * (double)nx_ * (double)ny_;
        for (size_t i = 0; i < size(); ++i)
            out[i] = bufOut_[i] / norm;
    }
    else
    {
        fftw_execute(planForward_);
        memcpy(out.data(), bufOut_, sizeof(double) * size());
    }
}

} // namespace PLACEMENT
