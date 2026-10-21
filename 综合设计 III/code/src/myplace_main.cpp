#include "myplace.h"
#include "placedata.h"
#include "bookshelf.h"
#include "eplace.h"
#include "legalize.h"
#include "gdsii.h"
#include "plot.h"
#include <climits>
#include <iostream>
using namespace std;

/** 在 argv[2..] 里找某个选项；argv[1] 是 .aux 路径，不参与选项匹配 */
static bool hasFlag(int argc, char *argv[], const char *flag)
{
    for (int i = 2; i < argc; i++)
        if (string(argv[i]) == flag) return true;
    return false;
}

/** 取 "--key value" 形式选项的值；没出现时返回 fallback */
static string optValue(int argc, char *argv[], const char *key, const string &fallback)
{
    for (int i = 2; i + 1 < argc; i++)
        if (string(argv[i]) == key) return string(argv[i + 1]);
    return fallback;
}

/** 从 argv[1] 里取出数据集名，如 "adaptec1/adaptec1.aux" -> "adaptec1"，用作结果行的标签 */
static string datasetName(const string &auxPath)
{
    string s = auxPath;
    size_t p = s.find_last_of("/\\");
    if (p != string::npos) s = s.substr(p + 1);
    size_t d = s.find('.');
    if (d != string::npos) s = s.substr(0, d);
    return s.empty() ? string("unnamed") : s;
}

/**
 * 程序入口：解析 BookShelf 电路并打印统计信息。
 *
 * 用法： ./myplace <aux 文件路径> [任务4 选项]
 *        路径要相对于运行目录，例如在 code/data/BookShelf 下执行
 *        ./myplace adaptec1/adaptec1.aux
 *
 * 读文件顺序固定为 aux -> scl -> nodes -> nets -> pl：
 *   scl 必须排在 nodes 前，因为要先确定 chipRegion 才能算 Fixed Area in Core。
 *
 * 任务4 选项（输出为 "key: value" 行，便于实验脚本收集成 CSV）：
 *   --hpwl            只输出初始布局的总 HPWL
 *   --random          跑随机布局
 *   --quad            跑二次方程解析布局
 *   --cluster         跑聚类驱动布局
 *   --seed <n>        随机种子（默认 20260923）
 *   --dataset <name>  结果行的数据集标签（默认从 .aux 文件名推）
 *   --save <file>     把布局结果写成 .pl
 *
 * 任务5 选项（必须显式指定 --eplace，不能与任务4 算法选项混用）：
 *   --eplace                     跑 ePlace 全局布局
 *   --eplace-init quad|pl|<file> 初值来源（默认 quad：任务4 二次方程）
 *   --bins <N>                   Bin 网格边长（默认 512）
 *   --target-density <d>         目标密度（默认 0.8）
 *   --max-iter <N>               最大迭代次数（默认 500）
 *   --gamma-scale <s>            LSE 平滑参数 / Bin 宽度（默认 0.1）
 *   --step-fraction <s>          单轮最大位移 / Bin 宽度（默认 0.5）
 *   --lambda <v>                 固定密度权重（默认自动初始化并动态更新）
 *   --trace                      打印每轮 HPWL / τ / λ
 *   --csv <file>                 追加一行结果到 CSV
 *
 * 任务6 选项（后处理，可跟在任意算法后面）：
 *   --plot <file>                输出布局图（.bmp；PNG 由批量脚本转换）
 *   --plot-from <file>           先读入 .pl 再绘图；不能与算法选项同用
 *   --plot-width <px>            画布宽度（默认 1600，上限 8000）
 *   --plot-nets <N|all>          叠加前 N 条网络（默认 0）
 *   --plot-crop core|bounds      绘图范围（默认 bounds）
 *   --plot-density               叠加密度热力图
 *   --plot-title <text>          覆盖自动标题
 *   --plot-stage <name>          覆盖阶段标签（pl/quad/cluster/eplace）
 *   --plot-meta <file>           输出绘图元数据（供 Python 独立复核）
 *   --gds <file>                 导出 GDSII（可选，不引第三方库）
 *
 * 任务7 选项（后处理，在算法/--plot-from 之后、--save 之前执行）：
 *   --legalize                   Abacus 合法化（行对齐 + 消除重叠 + 避障）
 *   --legalize-window <N>        候选行上下各 N 行（默认 8）
 *   --legalize-segments <N>      每行最多试探 N 个自由段（默认 4）
 *   --legalize-y-weight <w>      y 位移权重（默认 1.0）
 *   --legalize-trace             打印分段/候选统计
 *   --legalize-csv <file>        追加一行合法化指标到 CSV
 *
 * 每次调用只跑**一种**算法：三种算法各自负责自己的初值，
 * 不依赖上一次调用的残留状态，这样实验脚本可以独立地重复任何一行。
 *
 * ⚠ 不带任何选项时，标准输出必须与课堂测试1 参考输出**逐字节一致**
 *   （code/tests/classroom/verify.sh 用 cmp 比对），所以任务4 的输出一律放在选项分支里。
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

    // ---- 任务4/5/6：实验入口 ----
    const bool wantHPWL    = hasFlag(argc, argv, "--hpwl");
    const bool wantRandom  = hasFlag(argc, argv, "--random");
    const bool wantQuad    = hasFlag(argc, argv, "--quad");
    const bool wantCluster = hasFlag(argc, argv, "--cluster");
    const bool wantEplace  = hasFlag(argc, argv, "--eplace");
    const bool wantLegalize = hasFlag(argc, argv, "--legalize");

    const string plotPath = optValue(argc, argv, "--plot", "");
    const string plotFrom = optValue(argc, argv, "--plot-from", "");
    const string plotMeta = optValue(argc, argv, "--plot-meta", "");
    const string gdsPath  = optValue(argc, argv, "--gds", "");
    const bool wantPlot   = !plotPath.empty();
    const bool wantGds    = !gdsPath.empty();

    if (wantEplace && (wantHPWL || wantRandom || wantQuad || wantCluster))
    {
        cerr << "--eplace 不能与任务4 的 --hpwl/--random/--quad/--cluster 同时使用" << endl;
        return 1;
    }

    if (!plotFrom.empty() && !wantPlot && !wantGds && !wantLegalize &&
        optValue(argc, argv, "--save", "").empty())
    {
        cerr << "--plot-from 需要同时指定 --plot、--gds、--legalize 或 --save" << endl;
        return 1;
    }

    if (!wantLegalize)
    {
        const bool hasLegalizeTuning =
            !optValue(argc, argv, "--legalize-csv", "").empty() ||
            !optValue(argc, argv, "--legalize-window", "").empty() ||
            !optValue(argc, argv, "--legalize-segments", "").empty() ||
            !optValue(argc, argv, "--legalize-y-weight", "").empty() ||
            hasFlag(argc, argv, "--legalize-trace");
        if (hasLegalizeTuning)
        {
            cerr << "合法化选项需要同时指定 --legalize" << endl;
            return 1;
        }
    }

    if (!plotMeta.empty() && !wantPlot)
    {
        cerr << "--plot-meta 需要同时指定 --plot <file>" << endl;
        return 1;
    }

    if (!plotFrom.empty() &&
        (wantHPWL || wantRandom || wantQuad || wantCluster || wantEplace))
    {
        cerr << "--plot-from 只用于绘制已有布局，"
                "不能与 --hpwl/--random/--quad/--cluster/--eplace 同时使用" << endl;
        return 1;
    }

    if (!wantHPWL && !wantRandom && !wantQuad && !wantCluster && !wantEplace &&
        !wantPlot && !wantGds && !wantLegalize)
        return 0;                       // 默认路径：到 SUMMARIES 为止，逐字节对齐参考输出

    const unsigned seed = (unsigned)strtoul(
        optValue(argc, argv, "--seed", "20260923").c_str(), NULL, 10);
    const string datasetName_ = optValue(argc, argv, "--dataset", datasetName(auxPath));
    const string savePath     = optValue(argc, argv, "--save", "");

    // --plot-from：在绘图前读入一份现成的 .pl；它不改算法状态，也不与算法选项同用
    if (!plotFrom.empty())
    {
        if (ReadPLFile(plotFrom, *placedata) != 0)
        {
            cerr << "无法读取布局文件: " << plotFrom << endl;
            return 1;
        }
    }

    if (!wantEplace && (wantHPWL || wantRandom || wantQuad || wantCluster))
    {
        cout << "--- TASK4 ---" << endl;
        cout << "dataset: " << datasetName_ << endl;
        cout << "seed: " << seed << endl;
        cout << "hpwl_initial: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;
    }

    const bool doRandom  = wantRandom;
    const bool doQuad    = wantQuad;
    const bool doCluster = wantCluster;

    if (doRandom)
    {
        clock_t t0 = clock();
        PLACEMENT::randomPlacement(*placedata, seed);
        double elapsed = (double)(clock() - t0) / CLOCKS_PER_SEC;

        cout << "algorithm: random" << endl;
        cout << "hpwl: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;
        cout << "out_of_core: " << PLACEMENT::countOutOfCore(*placedata) << endl;
        cout << "time_s: " << elapsed << endl;
    }
    else if (doQuad)
    {
        PLACEMENT::QuadraticOptions opt;
        // --no-reweight：关掉跨网络重加权，只做一次均匀权重的求解。
        // 用于和「原始能量函数的数值优化」对照，验证 A/b 的推导没写错符号。
        if (hasFlag(argc, argv, "--no-reweight"))
        {
            opt.reweight = false;
            opt.maxOuterIterations = 1;      // 权重不变，多解几轮也是同一个解
        }
        // --no-clip：不裁剪边界，得到无约束最优解。仅用于数值验证，正常实验不要开。
        if (hasFlag(argc, argv, "--no-clip")) opt.clipToCore = false;
        // --tol：BiCGSTAB 收敛阈值。用于分析「阈值 vs 迭代次数 vs 解质量」的取舍。
        string tolStr = optValue(argc, argv, "--tol", "");
        if (!tolStr.empty()) opt.innerTolerance = atof(tolStr.c_str());
        // --max-outer：外层重加权迭代上限
        string moStr = optValue(argc, argv, "--max-outer", "");
        if (!moStr.empty()) opt.maxOuterIterations = atoi(moStr.c_str());
        PLACEMENT::PlacementResult res;
        clock_t t0 = clock();
        PLACEMENT::quadraticPlacement(*placedata, opt, res);
        res.timeSeconds = (double)(clock() - t0) / CLOCKS_PER_SEC;

        cout << "algorithm: quadratic" << endl;
        cout << "hpwl: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;
        cout << "outer_iterations: " << res.outerIterations << endl;
        cout << "last_inner_iterations: " << res.lastInnerIterations << endl;
        cout << "last_residual: " << res.lastResidual << endl;
        cout << "out_of_core: " << PLACEMENT::countOutOfCore(*placedata) << endl;
        cout << "time_s: " << res.timeSeconds << endl;

        // --trace：把每轮外迭代后的 HPWL 打出来，用于画收敛曲线
        if (hasFlag(argc, argv, "--trace") && !res.hpwlHistory.empty())
        {
            cout << "hpwl_trace:";
            for (size_t i = 0; i < res.hpwlHistory.size(); i++)
                cout << " " << (long long)res.hpwlHistory[i];
            cout << endl;
        }
    }
    else if (doCluster)
    {
        PLACEMENT::ClusterOptions opt;
        // 实验用的旋钮：簇数、簇内密度、簇间推开轮数
        string tc = optValue(argc, argv, "--target-clusters", "");
        if (!tc.empty()) opt.targetClusters = atoi(tc.c_str());
        string cd = optValue(argc, argv, "--cluster-density", "");
        if (!cd.empty()) opt.clusterDensity = atof(cd.c_str());
        string sp = optValue(argc, argv, "--spread-passes", "");
        if (!sp.empty()) opt.spreadPasses = atoi(sp.c_str());
        PLACEMENT::PlacementResult res;
        clock_t t0 = clock();
        PLACEMENT::clusterPlacement(*placedata, opt, res);
        res.timeSeconds = (double)(clock() - t0) / CLOCKS_PER_SEC;

        cout << "algorithm: cluster" << endl;
        cout << "hpwl: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;
        cout << "clusters: " << res.clusterCount << endl;
        cout << "cluster_levels: " << res.clusterLevels << endl;
        cout << "out_of_core: " << PLACEMENT::countOutOfCore(*placedata) << endl;
        cout << "time_s: " << res.timeSeconds << endl;

        // --trace：把每层粗化后的簇数打出来，用于画合并历史
        if (hasFlag(argc, argv, "--trace") && !res.clusterHistory.empty())
        {
            cout << "cluster_trace:";
            for (size_t i = 0; i < res.clusterHistory.size(); i++)
                cout << " " << res.clusterHistory[i];
            cout << endl;
        }
    }

    if (wantEplace)
    {
        PLACEMENT::EplaceOptions opt;

        const string binsStr = optValue(argc, argv, "--bins", "");
        if (!binsStr.empty())
        {
            int bins = atoi(binsStr.c_str());
            if (bins <= 0)
            {
                cerr << "--bins 必须是正整数" << endl;
                return 1;
            }
            opt.binsX = opt.binsY = bins;
        }

        const string densityStr = optValue(argc, argv, "--target-density", "");
        if (!densityStr.empty()) opt.targetDensity = atof(densityStr.c_str());
        if (!(opt.targetDensity > 0.0 && opt.targetDensity <= 1.0))
        {
            cerr << "--target-density 必须在 (0, 1] 内" << endl;
            return 1;
        }

        const string iterStr = optValue(argc, argv, "--max-iter", "");
        if (!iterStr.empty()) opt.maxIterations = atoi(iterStr.c_str());
        if (opt.maxIterations < 0)
        {
            cerr << "--max-iter 不能为负数" << endl;
            return 1;
        }

        const string gammaStr = optValue(argc, argv, "--gamma-scale", "");
        if (!gammaStr.empty()) opt.gammaScale = atof(gammaStr.c_str());
        if (!(opt.gammaScale > 0.0))
        {
            cerr << "--gamma-scale 必须大于 0" << endl;
            return 1;
        }

        const string stepStr = optValue(argc, argv, "--step-fraction", "");
        if (!stepStr.empty()) opt.stepFraction = atof(stepStr.c_str());
        if (!(opt.stepFraction > 0.0 && opt.stepFraction <= 1.0))
        {
            cerr << "--step-fraction 必须在 (0, 1] 内" << endl;
            return 1;
        }

        const string lambdaStr = optValue(argc, argv, "--lambda", "");
        if (!lambdaStr.empty()) opt.lambdaOverride = atof(lambdaStr.c_str());
        if (opt.lambdaOverride < 0.0)
        {
            cerr << "--lambda 不能为负数" << endl;
            return 1;
        }

        opt.trace = hasFlag(argc, argv, "--trace");
        opt.seed  = seed;

        const string initMode = optValue(argc, argv, "--eplace-init", "quad");
        double initSeconds = 0.0;

        if (initMode == "quad")
        {
            // 任务4 二次方程布局作为初值；与 --quad 分开，避免同一进程跑两遍
            PLACEMENT::QuadraticOptions qopt;
            PLACEMENT::PlacementResult qres;
            clock_t tInit = clock();
            PLACEMENT::quadraticPlacement(*placedata, qopt, qres);
            initSeconds = (double)(clock() - tInit) / CLOCKS_PER_SEC;
        }
        else if (initMode == "pl")
        {
            // 已经由正常解析流程从 .aux 指定的 .pl 读入，无需额外动作
        }
        else
        {
            if (ReadPLFile(initMode, *placedata) != 0)
            {
                cerr << "无法读取 ePlace 初值文件: " << initMode << endl;
                return 1;
            }
        }

        cout << "--- TASK5 ---" << endl;
        cout << "dataset: " << datasetName_ << endl;
        cout << "eplace_init: " << initMode << endl;
        cout << "eplace_init_time_s: " << initSeconds << endl;
        cout << "bins: " << opt.binsX << " x " << opt.binsY << endl;
        cout << "target_density: " << opt.targetDensity << endl;
        cout << "max_iter: " << opt.maxIterations << endl;
        cout << "hpwl_initial: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;

        PLACEMENT::EplaceResult res;
        clock_t t0 = clock();
        PLACEMENT::eplace(*placedata, opt, res);
        res.seconds = (double)(clock() - t0) / CLOCKS_PER_SEC;

        cout << "algorithm: eplace" << endl;
        cout << "hpwl: " << (long long)PLACEMENT::calcTotalHPWL(*placedata) << endl;
        cout << "filler_count: " << res.fillerCount << endl;
        cout << "particle_count: " << res.particleCount << endl;
        cout << "gamma: " << res.gamma << endl;
        cout << "lambda_initial: " << res.lambdaInitial << endl;
        cout << "tau_initial: " << res.tauInitial << endl;
        cout << "tau: " << res.tauFinal << endl;
        cout << "iterations: " << res.iterations << endl;
        cout << "time_s: " << res.seconds << endl;

        const string csvPath = optValue(argc, argv, "--csv", "");
        if (!csvPath.empty())
        {
            ofstream csv(csvPath.c_str(), ios::app);
            if (!csv.is_open())
            {
                cerr << "无法写入 CSV: " << csvPath << endl;
                return 1;
            }
            if (csv.tellp() == 0)
                csv << "dataset,hpwl_initial,hpwl,tau_initial,tau,"
                       "filler_count,particle_count,gamma,lambda_initial,"
                       "iterations,time_s,out_of_core\n";
            csv << datasetName_ << ","
                << (long long)res.hpwlInitial << ","
                << (long long)res.hpwlFinal << ","
                << res.tauInitial << ","
                << res.tauFinal << ","
                << res.fillerCount << ","
                << res.particleCount << ","
                << res.gamma << ","
                << res.lambdaInitial << ","
                << res.iterations << ","
                << res.seconds << ","
                << PLACEMENT::countOutOfCore(*placedata) << "\n";
        }
    }

    // ---- 任务7：Abacus 合法化（后处理） ----
    // 顺序固定：算法 / --plot-from → 合法化 → 保存 → 绘图 → GDS。
    bool legalizeFailed = false;
    if (wantLegalize)
    {
        PLACEMENT::LegalizeOptions lopt;

        const string windowStr = optValue(argc, argv, "--legalize-window", "");
        if (!windowStr.empty())
        {
            lopt.rowWindow = atoi(windowStr.c_str());
            if (lopt.rowWindow < 1)
            {
                cerr << "--legalize-window 必须是正整数" << endl;
                return 1;
            }
        }

        const string segStr = optValue(argc, argv, "--legalize-segments", "");
        if (!segStr.empty())
        {
            lopt.segmentsPerRow = atoi(segStr.c_str());
            if (lopt.segmentsPerRow < 1)
            {
                cerr << "--legalize-segments 必须是正整数" << endl;
                return 1;
            }
        }

        const string ywStr = optValue(argc, argv, "--legalize-y-weight", "");
        if (!ywStr.empty())
        {
            lopt.yWeight = atof(ywStr.c_str());
            if (!(lopt.yWeight > 0.0))
            {
                cerr << "--legalize-y-weight 必须大于 0" << endl;
                return 1;
            }
        }
        lopt.trace = hasFlag(argc, argv, "--legalize-trace");

        string legalizeInput = "pl";
        if (wantEplace)        legalizeInput = "eplace";
        else if (wantQuad)     legalizeInput = "quad";
        else if (wantCluster)  legalizeInput = "cluster";
        else if (wantRandom)   legalizeInput = "random";
        else if (!plotFrom.empty())
        {
            // 从文件名推断来源，便于 CSV 区分 eplace / quad / cluster
            if (plotFrom.find("_eplace") != string::npos)      legalizeInput = "eplace";
            else if (plotFrom.find("_quad") != string::npos)   legalizeInput = "quad";
            else if (plotFrom.find("_cluster") != string::npos) legalizeInput = "cluster";
        }

        PLACEMENT::LegalizeResult lres;
        const int legalizeRc = PLACEMENT::legalize(*placedata, lopt, lres);
        legalizeFailed = (legalizeRc != 0);

        cout << "--- TASK7 ---" << endl;
        cout << "dataset: " << datasetName_ << endl;
        cout << "legalize_input: " << legalizeInput << endl;
        cout << "cells: " << lres.cells << endl;
        cout << "rows: " << lres.rows << endl;
        cout << "segments: " << lres.segments << endl;
        cout << "candidate_trials: " << lres.candidateTrials << endl;
        cout << "unplaced: " << lres.unplaced << endl;
        cout << "unsupported: " << lres.unsupported << endl;
        cout << "hpwl_before: " << (long long)lres.hpwlBefore << endl;
        cout << "hpwl_after: " << (long long)lres.hpwlAfter << endl;
        cout << "hpwl_delta_pct: " << lres.hpwlDeltaPct << endl;
        cout << "overlap_pairs_before: " << lres.before.overlapPairs << endl;
        cout << "overlap_area_before: " << lres.before.overlapArea << endl;
        cout << "overlap_pairs_after: " << lres.after.overlapPairs << endl;
        cout << "overlap_area_after: " << lres.after.overlapArea << endl;
        cout << "fixed_overlap_pairs_before: " << lres.before.fixedOverlapPairs << endl;
        cout << "fixed_overlap_area_before: " << lres.before.fixedOverlapArea << endl;
        cout << "fixed_overlap_pairs_after: " << lres.after.fixedOverlapPairs << endl;
        cout << "fixed_overlap_area_after: " << lres.after.fixedOverlapArea << endl;
        cout << "row_alignment_before: " << lres.before.rowAlignmentPct << endl;
        cout << "row_alignment_after: " << lres.after.rowAlignmentPct << endl;
        cout << "site_alignment_before: " << lres.before.siteAlignmentPct << endl;
        cout << "site_alignment_after: " << lres.after.siteAlignmentPct << endl;
        cout << "out_of_core_before: " << lres.before.outOfCore << endl;
        cout << "out_of_core_after: " << lres.after.outOfCore << endl;
        cout << "displacement_l1: " << lres.displacementL1 << endl;
        cout << "displacement_l2: " << lres.displacementL2 << endl;
        cout << "displacement_max: " << lres.displacementMax << endl;
        cout << "time_s: " << lres.seconds << endl;

        const string lcsv = optValue(argc, argv, "--legalize-csv", "");
        if (!lcsv.empty())
        {
            ofstream csv(lcsv.c_str(), ios::app);
            if (!csv.is_open())
            {
                cerr << "无法写入 CSV: " << lcsv << endl;
                return 1;
            }
            if (csv.tellp() == 0)
                csv << "dataset,input,cells,rows,segments,candidate_trials,"
                       "unplaced,unsupported,hpwl_before,hpwl_after,hpwl_delta_pct,"
                       "overlap_pairs_before,overlap_area_before,"
                       "overlap_pairs_after,overlap_area_after,"
                       "fixed_overlap_pairs_after,fixed_overlap_area_after,"
                       "row_alignment_before,row_alignment_after,site_alignment_after,"
                       "out_of_core_before,out_of_core_after,"
                       "displacement_l1,displacement_l2,displacement_max,time_s\n";
            csv.precision(9);
            csv << datasetName_ << "," << legalizeInput << ","
                << lres.cells << "," << lres.rows << "," << lres.segments << ","
                << lres.candidateTrials << "," << lres.unplaced << ","
                << lres.unsupported << ","
                << (long long)lres.hpwlBefore << ","
                << (long long)lres.hpwlAfter << ","
                << lres.hpwlDeltaPct << ","
                << lres.before.overlapPairs << "," << lres.before.overlapArea << ","
                << lres.after.overlapPairs << "," << lres.after.overlapArea << ","
                << lres.after.fixedOverlapPairs << "," << lres.after.fixedOverlapArea << ","
                << lres.before.rowAlignmentPct << "," << lres.after.rowAlignmentPct << ","
                << lres.after.siteAlignmentPct << ","
                << lres.before.outOfCore << "," << lres.after.outOfCore << ","
                << lres.displacementL1 << "," << lres.displacementL2 << ","
                << lres.displacementMax << "," << lres.seconds << "\n";
        }

        if (legalizeFailed)
            cerr << "合法化未通过验收：unplaced=" << lres.unplaced
                 << "，row_alignment=" << lres.after.rowAlignmentPct
                 << "，site_alignment=" << lres.after.siteAlignmentPct
                 << "，overlap=" << lres.after.overlapArea
                 << "，fixed_overlap=" << lres.after.fixedOverlapArea
                 << "，out_of_core=" << lres.after.outOfCore << endl;
    }

    if (!savePath.empty())
    {
        if (PLACEMENT::savePlacement(*placedata, savePath) == 0)
            cout << "saved: " << savePath << endl;
    }

    // ---- 任务6：布局可视化（后处理） ----
    if (wantPlot)
    {
        PLOT::PlotOptions popt;
        popt.dataset = datasetName_;

        if (wantLegalize)     popt.stage = "legal";
        else if (wantEplace)  popt.stage = "eplace";
        else if (wantQuad)    popt.stage = "quad";
        else if (wantCluster) popt.stage = "cluster";
        else if (wantRandom)  popt.stage = "random";
        else if (!plotFrom.empty()) popt.stage = "custom";
        else                  popt.stage = "pl";

        // 批量脚本用 --plot-from 读缓存结果，显式告诉标题/元数据这是哪个阶段
        const string stageOverride = optValue(argc, argv, "--plot-stage", "");
        if (!stageOverride.empty())
            popt.stage = stageOverride;

        const string widthStr = optValue(argc, argv, "--plot-width", "");
        if (!widthStr.empty())
        {
            int w = atoi(widthStr.c_str());
            if (w < 64 || w > 8000)
            {
                cerr << "--plot-width 必须在 [64, 8000] 内" << endl;
                return 1;
            }
            popt.imageWidth = w;
        }

        const string netsStr = optValue(argc, argv, "--plot-nets", "");
        if (!netsStr.empty())
        {
            if (netsStr == "all")
            {
                popt.maxNets = INT_MAX;
            }
            else
            {
                int n = atoi(netsStr.c_str());
                if (n < 0)
                {
                    cerr << "--plot-nets 必须是非负整数或 all" << endl;
                    return 1;
                }
                popt.maxNets = n;
            }
        }

        const string cropStr = optValue(argc, argv, "--plot-crop", "bounds");
        if (cropStr == "core")       popt.cropCoreOnly = true;
        else if (cropStr == "bounds") popt.cropCoreOnly = false;
        else
        {
            cerr << "--plot-crop 只能是 core 或 bounds" << endl;
            return 1;
        }

        popt.drawDensity = hasFlag(argc, argv, "--plot-density");
        popt.title       = optValue(argc, argv, "--plot-title", "");

        PLOT::PlotResult pres;
        const int plotRc = PLOT::plotPlacement(*placedata, plotPath, popt, &pres);
        if (plotRc != 0)
        {
            cerr << "布局图输出失败: " << plotPath << endl;
            return 1;
        }

        cout << "--- TASK6 ---" << endl;
        cout << "plot: " << plotPath << endl;
        cout << "image: " << pres.imageW << " x " << pres.imageH << endl;
        cout << "bounds: (" << pres.bounds.llx << ", " << pres.bounds.lly
             << ") - (" << pres.bounds.urx << ", " << pres.bounds.ury << ")" << endl;
        cout << "scale: " << pres.scale << endl;
        cout << "nodes_drawn: " << pres.nodesDrawn << endl;
        cout << "macros_drawn: " << pres.macrosDrawn << endl;
        cout << "terminals_drawn: " << pres.terminalsDrawn << endl;
        cout << "rows_drawn: " << pres.rowsDrawn << endl;
        cout << "nets_drawn: " << pres.netsDrawn << endl;
        cout << "plot_time_s: " << pres.seconds << endl;

        if (!plotMeta.empty())
        {
            if (PLOT::writePlotMeta(*placedata, popt, pres, plotMeta) != 0)
            {
                cerr << "绘图元数据输出失败: " << plotMeta << endl;
                return 1;
            }
            cout << "plot_meta: " << plotMeta << endl;
        }
    }

    // ---- 任务6 可选：GDSII 导出 ----
    if (wantGds)
    {
        PLOT::GdsResult gres;
        if (PLOT::writeGds(*placedata, gdsPath, &gres) != 0)
        {
            cerr << "GDSII 输出失败: " << gdsPath << endl;
            return 1;
        }

        cout << "--- TASK6 GDS ---" << endl;
        cout << "gds: " << gdsPath << endl;
        cout << "gds_boundaries: " << gres.boundaries << endl;
        cout << "gds_bytes: " << gres.bytes << endl;
        cout << "gds_time_s: " << gres.seconds << endl;
    }

    return legalizeFailed ? 1 : 0;
}
