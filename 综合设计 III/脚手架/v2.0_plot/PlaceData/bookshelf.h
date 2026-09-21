#ifndef BOOKSHELF_H
#define BOOKSHELF_H

#include "placedata.h"

// ---------------------------------------------------------------------------
// 任务3：BookShelf 格式电路文件解析
//
// BookShelf 的一个电路由 6 个文件组成（同一目录下、主文件名相同）：
//   .aux   辅助文件，列出其余文件的文件名，是解析入口
//   .scl   布局区域约束：行数、每行的 Y 起点 / 行高 / site 宽度 / site 数
//   .nodes 单元清单：单元名、宽、高；行尾带 terminal 关键字的是固定终端
//   .nets  网表：每个网络连了哪些引脚，以及引脚相对单元原点的偏移
//   .pl    初始位置与朝向；带 /FIXED 的是固定单元
//   .wts   网络权重（本数据集为空，解析时跳过）
//
// 解析顺序固定为 aux -> scl -> nodes -> nets -> pl：
//   scl 必须排在 nodes 之前，因为要先定下 chipRegion 才能算 Fixed Area in Core。
// ---------------------------------------------------------------------------

/** .pl 里的朝向记号 -> 数值编码（adaptec1 只用到 N，其余留作后续任务使用） */
enum ORIENTATION
{
    ORIENT_N  = 0,  // 不旋转（默认朝向）
    ORIENT_S  = 1,  // 旋转 180 度
    ORIENT_E  = 2,  // 旋转 90 度
    ORIENT_W  = 3,  // 旋转 270 度
    ORIENT_FN = 4,  // 上下镜像
    ORIENT_FS = 5,  // 上下镜像 + 旋转 180 度
    ORIENT_FE = 6,  // 左右镜像 + 旋转 90 度
    ORIENT_FW = 7   // 左右镜像 + 旋转 270 度
};

/**
 * 读 .aux，取出其余 5 个文件名与所在目录，存进 db。
 * 回显命令行传进来的路径本身（形如 adaptec1/adaptec1.aux）。
 * @return 0 成功，-1 打不开文件
 */
int ReadAUXFile(string auxPath, PlaceData &db);

/**
 * 读 .scl：建 SiteRows、算出核心布局区域 chipRegion，
 * 并打印 CoreRegion 与 NumRows 两行。
 */
int ReadSCLFile(string path, PlaceData &db);

/**
 * 读 .nodes：建 Module，按 terminal 关键字分流到 db.Nodes 与 db.Terminals，
 * 同时填好 db.moduleMap 供 .nets 反查。打印 NumModules / NumNodes / Terminals。
 */
int ReadNodesFile(string path, PlaceData &db);

/**
 * 读 .nets：建 Net 与 Pin，把每个 Pin 同时挂到它所属的单元和网络上。
 * 打印 Nets / Pins / Max net degree / total pin number。
 */
int ReadNetsFile(string path, PlaceData &db);

/**
 * 读 .pl：填 Module 的左下角坐标 coor、中心 center、朝向，并标记 /FIXED。
 */
int ReadPLFile(string path, PlaceData &db);

/**
 * 由 db.Nodes 与 db.Terminals 汇总各项面积，须在 ReadPLFile 之后调用
 * （算 Fixed Area in Core 需要 .pl 给出的终端坐标）。
 */
void ComputeAreaSummaries(PlaceData &db);

/**
 * 打印 SUMMARIES 块。须先完成全部解析与 ComputeAreaSummaries。
 */
void PrintSummaries(PlaceData &db);

#endif
