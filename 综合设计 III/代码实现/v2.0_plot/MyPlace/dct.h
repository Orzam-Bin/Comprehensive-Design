#ifndef DCT_H
#define DCT_H

#include <vector>

struct fftw_plan_s;

namespace PLACEMENT
{

// ===========================================================================
// 任务5：二维 DCT-II / DCT-III 封装（FFTW3 real-to-real）
//
// 约定（与 FFTW 一致，行优先，index = y*nx + x）：
//   forward = REDFT10（DCT-II）：
//       Y[k,l] = 4 Σ_{i,j} x[i,j] cos(π(i+1/2)k/nx) cos(π(j+1/2)l/ny)
//   inverse = REDFT01（DCT-III）再除以 4*nx*ny，
//       因此 inverse(forward(x)) == x（在浮点误差内）。
//
// 计划在构造时创建一次，之后复用；每次执行把输入拷进内部缓冲区，
// 不依赖 FFTW 是否允许原地变换。
// ===========================================================================

class Dct2D
{
public:
    Dct2D(int nx, int ny);
    ~Dct2D();

    Dct2D(const Dct2D &) = delete;
    Dct2D &operator=(const Dct2D &) = delete;

    int nx() const { return nx_; }
    int ny() const { return ny_; }
    size_t size() const { return (size_t)nx_ * (size_t)ny_; }

    /**
     * 二维 DCT-II。in/out 长度必须等于 size()；两者可以是同一个 vector。
     */
    void forward(const std::vector<double> &in, std::vector<double> &out);

    /**
     * 二维逆 DCT（DCT-III 后除以 4*nx*ny）。
     * inverse(forward(x)) == x。
     */
    void inverse(const std::vector<double> &in, std::vector<double> &out);

private:
    void execute(const std::vector<double> &in, std::vector<double> &out,
                 bool inverseTransform);

    int nx_;
    int ny_;
    double *bufIn_;
    double *bufOut_;
    fftw_plan_s *planForward_;
    fftw_plan_s *planInverse_;
};

} // namespace PLACEMENT

#endif
