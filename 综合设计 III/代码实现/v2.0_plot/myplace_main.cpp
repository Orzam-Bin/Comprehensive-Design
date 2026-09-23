#include "myplace.h"
#include "placedata.h"
#include "bookshelf.h"
#include <iostream>
using namespace std;

/** 在 argv[2..] 里找某个选项；argv[1] 是 .aux 路径，不参与选项匹配 */
static bool hasFlag(int argc, char *argv[], const char *flag)
{
    for (int i = 2; i < argc; i++)
        if (string(argv[i]) == flag) return true;
    return false;
}

/**
 * 程序入口：解析 BookShelf 电路并打印统计信息。
 *
 * 用法： ./myplace <aux 文件路径> [任务4 选项]
 *        路径要相对于运行目录，例如在测试集目录下执行
 *        ./myplace adaptec1/adaptec1.aux
 *
 * 读文件顺序固定为 aux -> scl -> nodes -> nets -> pl：
 *   scl 必须排在 nodes 前，因为要先确定 chipRegion 才能算 Fixed Area in Core。
 *
 * 任务4 选项（可叠加，输出的数据供实验脚本收集）：
 *   --hpwl     解析完成后输出初始布局的总 HPWL
 *   --random   再做一次随机布局，并输出其总 HPWL
 *
 * ⚠ 不带任何选项时，标准输出必须与课堂测试1 参考输出**逐字节一致**
 *   （课堂测试/verify.sh 用 cmp 比对），所以任务4 的输出一律放在选项分支里。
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
    (void)myplacer;

    // ---- 任务4：初始布局实验入口 ----
    bool wantHPWL   = hasFlag(argc, argv, "--hpwl");
    bool wantRandom = hasFlag(argc, argv, "--random");

    if (wantHPWL || wantRandom)
    {
        const unsigned seed = 20260923;

        cout << "--- TASK4 ---" << endl;
        cout << "HPWL_initial: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;

        if (wantRandom)
        {
            PLACEMENT::randomPlacement(*placedata, seed);
            cout << "HPWL_random: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;
        }
    }

    return 0;
}
