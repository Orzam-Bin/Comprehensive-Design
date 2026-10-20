#include "gdsii.h"
#include "plot.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>

namespace PLOT
{

namespace
{

typedef unsigned char byte;

// GDSII 记录类型
const uint8_t R_HEADER   = 0x00;
const uint8_t R_BGNLIB   = 0x01;
const uint8_t R_LIBNAME  = 0x02;
const uint8_t R_UNITS    = 0x03;
const uint8_t R_ENDLIB   = 0x04;
const uint8_t R_BGNSTR   = 0x05;
const uint8_t R_STRNAME  = 0x06;
const uint8_t R_ENDSTR   = 0x07;
const uint8_t R_BOUNDARY = 0x08;
const uint8_t R_LAYER    = 0x0D;
const uint8_t R_DATATYPE = 0x0E;
const uint8_t R_XY       = 0x10;
const uint8_t R_ENDEL    = 0x11;

void appendU16(std::vector<byte> &v, uint16_t x)
{
    v.push_back((byte)(x >> 8));
    v.push_back((byte)(x & 0xFF));
}

void appendI16(std::vector<byte> &v, int16_t x)
{
    appendU16(v, (uint16_t)x);
}

void appendI32(std::vector<byte> &v, int32_t x)
{
    uint32_t u = (uint32_t)x;
    v.push_back((byte)(u >> 24));
    v.push_back((byte)(u >> 16));
    v.push_back((byte)(u >> 8));
    v.push_back((byte)(u & 0xFF));
}

/**
 * GDSII 8 字节实数：
 *   1 位符号 + 7 位 excess-64 指数 + 56 位尾数（16 进制科学计数法）。
 *   值 = (-1)^sign * mantissa / 2^56 * 16^(exponent-64)
 */
uint64_t encodeReal(double value)
{
    if (value == 0.0) return 0;

    const bool negative = value < 0.0;
    double v = std::fabs(value);
    int exp = 64;

    while (v >= 1.0)
    {
        v /= 16.0;
        ++exp;
    }
    while (v < 1.0 / 16.0)
    {
        v *= 16.0;
        --exp;
    }

    uint64_t mant = (uint64_t)std::llround(v * 72057594037927936.0); // 2^56
    if (mant >= (1ULL << 56))
    {
        mant >>= 4;
        ++exp;
    }

    uint64_t out = ((uint64_t)(exp & 0x7F) << 56) |
                   (mant & 0x00FFFFFFFFFFFFFFULL);
    if (negative) out |= (1ULL << 63);
    return out;
}

void appendReal(std::vector<byte> &v, double x)
{
    const uint64_t u = encodeReal(x);
    for (int shift = 56; shift >= 0; shift -= 8)
        v.push_back((byte)((u >> shift) & 0xFF));
}

/** 写一条记录；长度字段包含 4 字节头，奇数长度补 0 */
void writeRecord(std::ofstream &out, uint8_t type, uint8_t dataType,
                 const std::vector<byte> &data)
{
    size_t len = 4 + data.size();
    if (len & 1) ++len;

    out.put((char)((len >> 8) & 0xFF));
    out.put((char)(len & 0xFF));
    out.put((char)type);
    out.put((char)dataType);

    for (size_t i = 0; i < data.size(); ++i)
        out.put((char)data[i]);
    if (data.size() & 1)
        out.put(0);
}

void writeRecordNoData(std::ofstream &out, uint8_t type)
{
    std::vector<byte> empty;
    writeRecord(out, type, 0x00, empty);
}

void writeI16Record(std::ofstream &out, uint8_t type, int16_t value)
{
    std::vector<byte> data;
    appendI16(data, value);
    writeRecord(out, type, 0x02, data);
}

void writeAsciiRecord(std::ofstream &out, uint8_t type, const std::string &s)
{
    std::vector<byte> data(s.begin(), s.end());
    // GDSII 字符串长度为奇数时补 NUL
    if (data.size() & 1) data.push_back(0);
    writeRecord(out, type, 0x06, data);
}

void writeTimestamp(std::ofstream &out, uint8_t type)
{
    // 固定时间戳，保证同样输入得到同样文件（不写当前时间）
    static const int16_t stamp[12] = {
        2026, 10, 20, 0, 0, 0,
        2026, 10, 20, 0, 0, 0
    };

    std::vector<byte> data;
    for (int i = 0; i < 12; ++i)
        appendI16(data, stamp[i]);
    writeRecord(out, type, 0x02, data);
}

int32_t toDbCoordinate(double v)
{
    const double r = std::floor(v + 0.5);   // llround 的等价写法，避免负零歧义
    if (r > (double)std::numeric_limits<int32_t>::max())
        return std::numeric_limits<int32_t>::max();
    if (r < (double)std::numeric_limits<int32_t>::min())
        return std::numeric_limits<int32_t>::min();
    return (int32_t)r;
}

/** 写一个矩形 BOUNDARY；宽或高为 0 时跳过 */
bool writeBoundary(std::ofstream &out, int layer,
                   double llx, double lly, double urx, double ury)
{
    const int32_t x0 = toDbCoordinate(llx);
    const int32_t y0 = toDbCoordinate(lly);
    const int32_t x1 = toDbCoordinate(urx);
    const int32_t y1 = toDbCoordinate(ury);
    if (x1 <= x0 || y1 <= y0) return false;

    writeRecordNoData(out, R_BOUNDARY);
    writeI16Record(out, R_LAYER, (int16_t)layer);
    writeI16Record(out, R_DATATYPE, 0);

    std::vector<byte> xy;
    appendI32(xy, x0); appendI32(xy, y0);
    appendI32(xy, x1); appendI32(xy, y0);
    appendI32(xy, x1); appendI32(xy, y1);
    appendI32(xy, x0); appendI32(xy, y1);
    appendI32(xy, x0); appendI32(xy, y0);   // 闭合
    writeRecord(out, R_XY, 0x03, xy);

    writeRecordNoData(out, R_ENDEL);
    return true;
}

bool hasGdsExtension(const std::string &path)
{
    std::string low(path);
    for (size_t i = 0; i < low.size(); ++i)
        low[i] = (char)std::tolower((unsigned char)low[i]);
    return (low.size() >= 4 && low.compare(low.size() - 4, 4, ".gds") == 0) ||
           (low.size() >= 6 && low.compare(low.size() - 6, 6, ".gdsii") == 0);
}

} // namespace

int writeGds(const PlaceData &db, const std::string &path, GdsResult *result)
{
    const clock_t t0 = clock();

    if (!hasGdsExtension(path))
    {
        std::cerr << "[gds] 输出文件必须是 .gds 或 .gdsii: " << path << std::endl;
        return -2;
    }
    if (ensureParentDir(path) != 0)
        return -1;

    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out)
    {
        std::cerr << "[gds] 无法写入: " << path << std::endl;
        return -1;
    }

    // ---- 文件头 ----
    writeI16Record(out, R_HEADER, 600);
    writeTimestamp(out, R_BGNLIB);
    writeAsciiRecord(out, R_LIBNAME, "MYPLACE");

    {
        std::vector<byte> units;
        appendReal(units, 0.001);   // 1 DB unit = 0.001 用户单位
        appendReal(units, 1e-9);    // 1 DB unit = 1e-9 米
        writeRecord(out, R_UNITS, 0x05, units);
    }

    // ---- 结构 ----
    writeTimestamp(out, R_BGNSTR);
    writeAsciiRecord(out, R_STRNAME, "TOP");

    int boundaries = 0;

    // 标准单元 layer 1，宏单元 layer 2
    for (size_t i = 0; i < db.Nodes.size(); ++i)
    {
        const Module *m = db.Nodes[i];
        if (!m) continue;
        const int layer = m->isMacro ? 2 : 1;
        // 先用 double 做加法：float + float 会在 1/2 边界上先舍入到
        // 16387.5，再 floor(+0.5) 就多进 1 个单位。
        if (writeBoundary(out, layer,
                          (double)m->coor.x, (double)m->coor.y,
                          (double)m->coor.x + (double)m->width,
                          (double)m->coor.y + (double)m->height))
            ++boundaries;
    }

    // 固定终端 layer 3
    for (size_t i = 0; i < db.Terminals.size(); ++i)
    {
        const Module *m = db.Terminals[i];
        if (!m) continue;
        if (writeBoundary(out, 3,
                          (double)m->coor.x, (double)m->coor.y,
                          (double)m->coor.x + (double)m->width,
                          (double)m->coor.y + (double)m->height))
            ++boundaries;
    }

    // 核心区域边框 layer 10
    if (db.chipRegion.ur.x > db.chipRegion.ll.x &&
        db.chipRegion.ur.y > db.chipRegion.ll.y)
    {
        if (writeBoundary(out, 10,
                          db.chipRegion.ll.x, db.chipRegion.ll.y,
                          db.chipRegion.ur.x, db.chipRegion.ur.y))
            ++boundaries;
    }

    writeRecordNoData(out, R_ENDSTR);
    writeRecordNoData(out, R_ENDLIB);

    out.seekp(0, std::ios::end);
    const long long bytes = (long long)out.tellp();
    out.close();

    if (result)
    {
        result->boundaries = boundaries;
        result->bytes = bytes;
        result->seconds = (double)(clock() - t0) / CLOCKS_PER_SEC;
    }
    return 0;
}

} // namespace PLOT
