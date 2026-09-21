#include "myplace.h"
#include "placedata.h"
#include "bookshelf.h"
#include <iostream>
using namespace std;

/**
 * 程序入口：解析 BookShelf 电路并打印统计信息。
 *
 * 用法： ./myplace <aux 文件路径>
 *        路径要相对于运行目录，例如在测试集目录下执行
 *        ./myplace adaptec1/adaptec1.aux
 *
 * 读文件顺序固定为 aux -> scl -> nodes -> nets -> pl：
 *   scl 必须排在 nodes 前，因为要先确定 chipRegion 才能算 Fixed Area in Core。
 */
int main(int argc, char *argv[])
{
    PlaceData *placedata = new PlaceData();

    string auxPath = "adaptec1/adaptec1.aux";
    if (argc > 1) auxPath = argv[1];

    cout << "Use BOOKSHELF placement format" << endl;

    if (ReadAUXFile(auxPath, *placedata) != 0)
        return 1;

    // .aux 里给的是裸文件名，要拼上 .aux 所在目录才能打开
    ReadSCLFile  (placedata->auxDir + placedata->sclName,   *placedata);
    ReadNodesFile(placedata->auxDir + placedata->nodesName, *placedata);
    ReadNetsFile (placedata->auxDir + placedata->netsName,  *placedata);
    ReadPLFile   (placedata->auxDir + placedata->plName,    *placedata);

    ComputeAreaSummaries(*placedata);
    PrintSummaries(*placedata);

    // 任务4/5 的布局器，这里先建出来占位（构造函数目前只保存 db 指针）
    MyPlacer *myplacer = new MyPlacer(placedata);

    return 0;
}
