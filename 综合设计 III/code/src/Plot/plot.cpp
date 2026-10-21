#include "plot.h"
#include "render.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>

#include <sys/stat.h>
#include <sys/types.h>

namespace PLOT
{

namespace
{
std::string lowerCopy(const std::string &s)
{
    std::string out(s);
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = (char)std::tolower((unsigned char)out[i]);
    return out;
}

bool hasBmpExtension(const std::string &path)
{
    const std::string low = lowerCopy(path);
    return low.size() >= 4 && low.compare(low.size() - 4, 4, ".bmp") == 0;
}

bool makeOneDir(const std::string &path)
{
    if (path.empty() || path == "." || path == "/")
        return true;
    if (::mkdir(path.c_str(), 0777) == 0)
        return true;
    return errno == EEXIST;
}
} // namespace

int ensureParentDir(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos || slash == 0)
        return 0;                       // 当前目录或根目录

    const std::string dir = path.substr(0, slash);
    if (dir.empty())
        return 0;

    // 逐级创建；遇到已经存在的目录继续往下走
    for (size_t i = 1; i <= dir.size(); ++i)
    {
        if (i != dir.size() && dir[i] != '/')
            continue;

        const std::string sub = dir.substr(0, i);
        if (!makeOneDir(sub))
        {
            std::cerr << "[plot] 无法创建目录: " << sub
                      << " (" << std::strerror(errno) << ")" << std::endl;
            return -1;
        }
    }
    return 0;
}

int plotPlacement(const PlaceData &db, const std::string &path,
                  const PlotOptions &opt, PlotResult *result)
{
    const clock_t t0 = clock();

    // 任务6 的 C++ 侧只写 BMP：不链接 libpng，PNG 交给批量脚本转换。
    // 明确报错，避免把 BMP 内容写成 .png 后缀。
    if (!hasBmpExtension(path))
    {
        std::cerr << "[plot] 任务6 的 C++ 绘图只支持 .bmp 输出；"
                     "PNG 请用 code/experiments/scripts/convert_bmp.py 转换: " << path << std::endl;
        return -2;
    }

    if (ensureParentDir(path) != 0)
        return -3;

    Rect bounds = opt.cropCoreOnly ? coreBounds(db) : computePlotBounds(db);
    Transform tf = makeTransform(bounds, opt.imageWidth, opt.margin);

    RenderStats stats;
    const int rc = renderPlacement(db, tf, opt, path, &stats);
    if (rc != 0)
        return rc;

    const double seconds = (double)(clock() - t0) / CLOCKS_PER_SEC;

    if (result)
    {
        result->imageW        = tf.imageW;
        result->imageH        = tf.imageH;
        result->scale         = tf.scale;
        result->bounds        = tf.bounds;
        result->transform     = tf;
        result->nodesDrawn    = stats.nodesDrawn;
        result->macrosDrawn   = stats.macrosDrawn;
        result->terminalsDrawn = stats.terminalsDrawn;
        result->rowsDrawn     = stats.rowsDrawn;
        result->netsDrawn     = stats.netsDrawn;
        result->seconds       = seconds;
    }
    return 0;
}

int writePlotMeta(const PlaceData &db, const PlotOptions &opt,
                  const PlotResult &result, const std::string &path)
{
    if (result.imageW <= 0 || result.imageH <= 0)
    {
        std::cerr << "[plot] 元数据缺少有效画布尺寸" << std::endl;
        return -1;
    }
    if (ensureParentDir(path) != 0)
        return -1;

    std::ofstream out(path.c_str());
    if (!out)
    {
        std::cerr << "[plot] 无法写入元数据: " << path << std::endl;
        return -1;
    }

    const Rect core = coreBounds(db);
    out << "version 1\n";
    out << "dataset " << (opt.dataset.empty() ? "unknown" : opt.dataset) << "\n";
    out << "stage "   << (opt.stage.empty()   ? "unknown" : opt.stage)   << "\n";
    out << "image "  << result.imageW << " " << result.imageH << "\n";
    out << "bounds " << result.bounds.llx << " " << result.bounds.lly
        << " " << result.bounds.urx << " " << result.bounds.ury << "\n";
    out << "core "   << core.llx << " " << core.lly
        << " " << core.urx << " " << core.ury << "\n";

    out << std::setprecision(12);
    out << "scale "  << result.scale << "\n";
    out << "margin " << result.transform.marginX << " "
        << result.transform.marginY << "\n";
    out << "counts nodes " << db.Nodes.size()
        << " terminals " << db.Terminals.size()
        << " rows " << db.SiteRows.size() << "\n";

    // 采样：前 100 + 后 100 + 等距抽样，避免 50 万行
    std::set<size_t> nodeIdx;
    const size_t n = db.Nodes.size();
    if (n <= 400)
    {
        for (size_t i = 0; i < n; ++i) nodeIdx.insert(i);
    }
    else
    {
        for (size_t i = 0; i < 100 && i < n; ++i) nodeIdx.insert(i);
        for (size_t i = (n > 100 ? n - 100 : 0); i < n; ++i) nodeIdx.insert(i);
        const size_t stride = std::max<size_t>(1, n / 1000);
        for (size_t i = 0; i < n; i += stride) nodeIdx.insert(i);
    }

    for (std::set<size_t>::const_iterator it = nodeIdx.begin();
         it != nodeIdx.end(); ++it)
    {
        const Module *m = db.Nodes[*it];
        if (!m) continue;
        const double x = m->coor.x;
        const double y = m->coor.y;
        const long px = (long)std::llround(result.transform.sx(x));
        const long py = (long)std::llround(result.transform.sy(y));
        out << "node " << *it << " " << x << " " << y << " "
            << px << " " << py << " "
            << (m->isMacro ? "macro" : "standard") << "\n";
    }

    std::set<size_t> termIdx;
    const size_t t = db.Terminals.size();
    if (t <= 2000)
    {
        for (size_t i = 0; i < t; ++i) termIdx.insert(i);
    }
    else
    {
        for (size_t i = 0; i < 100; ++i) termIdx.insert(i);
        for (size_t i = t - 100; i < t; ++i) termIdx.insert(i);
        const size_t stride = std::max<size_t>(1, t / 1000);
        for (size_t i = 0; i < t; i += stride) termIdx.insert(i);
    }

    for (std::set<size_t>::const_iterator it = termIdx.begin();
         it != termIdx.end(); ++it)
    {
        const Module *m = db.Terminals[*it];
        if (!m) continue;
        const double x = m->coor.x;
        const double y = m->coor.y;
        const long px = (long)std::llround(result.transform.sx(x));
        const long py = (long)std::llround(result.transform.sy(y));
        out << "terminal " << *it << " " << x << " " << y << " "
            << px << " " << py << " terminal\n";
    }

    out.close();
    return 0;
}

} // namespace PLOT
