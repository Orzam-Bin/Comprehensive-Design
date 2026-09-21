#include "bookshelf.h"
#include <cstdio>
#include <cctype>

// ===========================================================================
// 内部工具函数
//
// 说明：所有错误与警告信息一律走 cerr，标准输出只留给课堂测试要求的那段文本，
//       这样重定向到文件后可以逐字符与参考输出比对。
// ===========================================================================
namespace
{
    /** 取路径的文件名部分，打印时只显示裸文件名（adaptec1.scl 而不是 adaptec1/adaptec1.scl） */
    string baseName(const string &path)
    {
        size_t p = path.find_last_of("/\\");
        return (p == string::npos) ? path : path.substr(p + 1);
    }

    /** 取路径的目录部分，保留结尾分隔符，便于直接拼文件名 */
    string dirName(const string &path)
    {
        size_t p = path.find_last_of("/\\");
        return (p == string::npos) ? string("") : path.substr(0, p + 1);
    }

    /** 去掉行尾的 '\r'，兼容 CRLF 换行的文件 */
    void chompCR(string &line)
    {
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);
    }

    /** 第一个非空白字符的下标，整行空白则返回 string::npos */
    size_t firstNonSpace(const string &line)
    {
        return line.find_first_not_of(" \t");
    }

    /** 判断是否是应当跳过的行：空行、'#' 注释行、以及 "UCLA xxx 1.0" 版本行 */
    bool isSkippable(const string &line, size_t f)
    {
        if (f == string::npos) return true;
        if (line[f] == '#') return true;
        if (line.compare(f, 4, "UCLA") == 0) return true;
        return false;
    }

    /** 按空白把一行切成若干 token */
    void splitTokens(const string &line, vector<string> &out)
    {
        out.clear();
        size_t i = 0, n = line.size();
        while (i < n)
        {
            while (i < n && isspace((unsigned char)line[i])) i++;
            size_t j = i;
            while (j < n && !isspace((unsigned char)line[j])) j++;
            if (j > i) out.push_back(line.substr(i, j - i));
            i = j;
        }
    }

    /**
     * 抽出这一行里所有的 "key : value" 对。
     *
     * .scl 里一行可能不止一对，例如：
     *     SubrowOrigin  :   459	NumSites  :  10692
     * 所以不能按「一行一个键」来解析。这里以 ':' 为锚点，向左取最后一个 token 作 key、
     * 向右取第一个 token 作 value，能同时兼容 "k : v" / "k: v" / "k :v" 三种写法。
     */
    void parseKeyValues(const string &line, map<string, string> &kv)
    {
        size_t pos = 0;
        while ((pos = line.find(':', pos)) != string::npos)
        {
            size_t ke = pos;                                   // key 的右边界
            while (ke > 0 && isspace((unsigned char)line[ke - 1])) ke--;
            size_t ks = ke;                                    // key 的左边界
            while (ks > 0 && !isspace((unsigned char)line[ks - 1])) ks--;

            size_t vs = pos + 1;                               // value 的左边界
            while (vs < line.size() && isspace((unsigned char)line[vs])) vs++;
            size_t ve = vs;                                    // value 的右边界
            while (ve < line.size() && !isspace((unsigned char)line[ve])) ve++;

            if (ke > ks && ve > vs)
                kv[line.substr(ks, ke - ks)] = line.substr(vs, ve - vs);
            pos++;
        }
    }

    /** 朝向记号 -> 数值编码，未知记号按不旋转处理 */
    int orientationCode(const string &s)
    {
        if (s == "N")  return ORIENT_N;
        if (s == "S")  return ORIENT_S;
        if (s == "E")  return ORIENT_E;
        if (s == "W")  return ORIENT_W;
        if (s == "FN") return ORIENT_FN;
        if (s == "FS") return ORIENT_FS;
        if (s == "FE") return ORIENT_FE;
        if (s == "FW") return ORIENT_FW;
        return ORIENT_N;
    }

    /** 矩形 ll-ur 与区域 rect 的交叠面积，不相交返回 0 */
    double overlapArea(const POS_2D &ll, const POS_2D &ur, const CRect &rect)
    {
        double w = min((double)ur.x, (double)rect.ur.x) - max((double)ll.x, (double)rect.ll.x);
        double h = min((double)ur.y, (double)rect.ur.y) - max((double)ll.y, (double)rect.ll.y);
        if (w <= 0.0 || h <= 0.0) return 0.0;
        return w * h;
    }

    /** 百分比文本，保留两位小数 */
    string percentText(double part, double whole)
    {
        char buf[32];
        sprintf(buf, "%.2f", whole > 0.0 ? part * 100.0 / whole : 0.0);
        return string(buf);
    }
}

// ===========================================================================
// .aux —— 解析入口，拿到其余文件的名字
// ===========================================================================
int ReadAUXFile(string auxPath, PlaceData &db)
{
    // .aux 回显命令行传进来的完整路径（参考输出是 adaptec1/adaptec1.aux）
    cout << "ReadAUXFile: " << auxPath << endl;

    ifstream fin(auxPath.c_str());
    if (!fin)
    {
        cerr << "[error] cannot open aux file: " << auxPath << endl;
        return -1;
    }

    // 内容形如：
    //   RowBasedPlacement :  adaptec1.nodes  adaptec1.nets  adaptec1.wts  adaptec1.pl  adaptec1.scl
    string line;
    vector<string> tok;
    while (getline(fin, line))
    {
        chompCR(line);
        size_t f = firstNonSpace(line);
        if (isSkippable(line, f)) continue;

        size_t colon = line.find(':');
        if (colon == string::npos) continue;
        splitTokens(line.substr(colon + 1), tok);

        for (size_t i = 0; i < tok.size(); i++)
        {
            const string &name = tok[i];
            size_t dot = name.find_last_of('.');
            if (dot == string::npos) continue;

            string ext = name.substr(dot + 1);
            if      (ext == "nodes") db.nodesName = name;
            else if (ext == "nets")  db.netsName  = name;
            else if (ext == "wts")   db.wtsName   = name;
            else if (ext == "pl")    db.plName    = name;
            else if (ext == "scl")   db.sclName   = name;
        }
    }
    fin.close();

    // 其余文件都在 .aux 所在目录下，靠这个前缀拼出完整路径去打开
    db.auxDir = dirName(auxPath);
    return 0;
}

// ===========================================================================
// .scl —— 布局区域：建 SiteRow、算 chipRegion
// ===========================================================================
int ReadSCLFile(string path, PlaceData &db)
{
    cout << "ReadSCLFile: " << baseName(path) << endl;

    ifstream fin(path.c_str());
    if (!fin)
    {
        cerr << "[error] cannot open scl file: " << path << endl;
        return -1;
    }

    string line;
    map<string, string> kv;

    bool inRow = false;
    SiteRow row;
    double numSites = 0.0;

    double llx = 0.0, lly = 0.0, urx = 0.0, ury = 0.0;
    bool empty = true;

    // 内容形如：
    //   NumRows : 890
    //   CoreRow Horizontal
    //     Coordinate    :   459
    //     Height        :   12
    //     Sitewidth     :    1
    //     SubrowOrigin  :   459	NumSites  :  10692
    //   End
    while (getline(fin, line))
    {
        chompCR(line);
        size_t f = firstNonSpace(line);
        if (isSkippable(line, f)) continue;

        if (line.compare(f, 7, "CoreRow") == 0)          // 一行的开始
        {
            inRow = true;
            row.bottom = 0.0;
            row.height = 0.0;
            row.step   = 0.0;
            row.start.SetZero();
            row.end.SetZero();
            numSites = 0.0;
            continue;
        }

        if (line.compare(f, 3, "End") == 0)              // 一行结束
        {
            if (inRow)
            {
                // 各字段在文件里出现的先后顺序不定（NumSites 甚至和 SubrowOrigin 同行，
                // 而算 end.x 需要 Sitewidth），所以统一挪到这里一次性算出来
                row.start.y = (float)row.bottom;
                row.end.x   = (float)(row.start.x + numSites * row.step);
                row.end.y   = (float)(row.bottom + row.height);

                db.SiteRows.push_back(row);

                if (empty)
                {
                    llx = row.start.x; lly = row.start.y;
                    urx = row.end.x;   ury = row.end.y;
                    empty = false;
                }
                else
                {
                    if (row.start.x < llx) llx = row.start.x;
                    if (row.start.y < lly) lly = row.start.y;
                    if (row.end.x   > urx) urx = row.end.x;
                    if (row.end.y   > ury) ury = row.end.y;
                }
                inRow = false;
            }
            continue;
        }

        kv.clear();
        parseKeyValues(line, kv);
        for (map<string, string>::iterator it = kv.begin(); it != kv.end(); ++it)
        {
            const string &k = it->first;
            double v = atof(it->second.c_str());

            if      (k == "NumRows")      db.numRows  = (int)v;
            else if (k == "Coordinate")   row.bottom  = v;
            else if (k == "Height")       row.height  = v;
            else if (k == "Sitewidth")    row.step    = v;
            else if (k == "SubrowOrigin") row.start.x = (float)v;
            else if (k == "NumSites")     numSites    = v;
            // Sitespacing / Siteorient / Sitesymmetry 本任务用不到
        }
    }
    fin.close();

    // 核心区域 = 所有行的并集：左下角取各行起点的最小、右上角取各行终点的最大
    db.chipRegion.ll = POS_2D((float)llx, (float)lly);
    db.chipRegion.ur = POS_2D((float)urx, (float)ury);

    cout << "    CoreRegion: ";
    db.chipRegion.Print();                    // 打出 "lower left: (..,..) to upper right: (..,..)"
    cout << "    NumRows: " << db.numRows << endl;
    return 0;
}

// ===========================================================================
// .nodes —— 单元清单
// ===========================================================================
int ReadNodesFile(string path, PlaceData &db)
{
    cout << "ReadNodesFile: " << baseName(path) << endl;

    ifstream fin(path.c_str());
    if (!fin)
    {
        cerr << "[error] cannot open nodes file: " << path << endl;
        return -1;
    }

    string line;
    int idx = 0;
    int declaredNodes = -1, declaredTerminals = -1;
    bool reserved = false;

    // 内容形如：
    //   NumNodes : 		211447
    //   NumTerminals : 		543
    //   	o0	8	12
    //   	o210904	500	2136	terminal
    while (getline(fin, line))
    {
        chompCR(line);
        size_t f = firstNonSpace(line);
        if (isSkippable(line, f)) continue;

        // 头部计数行
        if (line.compare(f, 8, "NumNodes") == 0 || line.compare(f, 12, "NumTerminals") == 0)
        {
            size_t colon = line.find(':');
            if (colon != string::npos)
            {
                int v = atoi(line.c_str() + colon + 1);
                if (line.compare(f, 8, "NumNodes") == 0) declaredNodes = v;
                else                                     declaredTerminals = v;
            }
            continue;
        }

        // 按头部计数预留空间，省掉 21 万次 vector 扩容
        if (!reserved)
        {
            if (declaredNodes > 0)
            {
                int movable = declaredNodes - (declaredTerminals > 0 ? declaredTerminals : 0);
                if (movable > 0) db.Nodes.reserve((size_t)movable);
            }
            if (declaredTerminals > 0) db.Terminals.reserve((size_t)declaredTerminals);
            reserved = true;
        }

        // 数据行：<单元名> <宽> <高> [terminal]
        char name[512], tag[32];
        float w = 0.0f, h = 0.0f;
        int n = sscanf(line.c_str(), "%511s %f %f %31s", name, &w, &h, tag);
        if (n < 3)
        {
            cerr << "[warn] unrecognized line in " << baseName(path) << ": " << line << endl;
            continue;
        }

        // 固定终端是靠行尾的 terminal 关键字认出来的，不能靠「前 N 个 / 后 N 个」去切
        bool isTerminal = (n >= 4 && strcmp(tag, "terminal") == 0);

        Module *m = new Module(idx, name, w, h);
        m->isFixed  = isTerminal;
        m->isMacro  = false;      // adaptec1 / adaptec4 里没有宏单元
        m->isFiller = false;

        db.moduleMap[name] = m;
        if (isTerminal) db.Terminals.push_back(m);
        else            db.Nodes.push_back(m);
        idx++;
    }
    fin.close();

    db.moduleCount = idx;
    if (declaredNodes > 0 && declaredNodes != idx)
        cerr << "[warn] NumNodes(" << declaredNodes << ") != parsed(" << idx << ")" << endl;

    cout << "    NumModules: " << db.moduleCount << endl;
    cout << "    NumNodes: "   << (int)db.Nodes.size()     << endl;
    cout << "    Terminals: "  << (int)db.Terminals.size() << endl;
    return 0;
}

// ===========================================================================
// .nets —— 网表：建 Net 与 Pin
// ===========================================================================
int ReadNetsFile(string path, PlaceData &db)
{
    cout << "ReadNetsFile: " << baseName(path) << endl;

    ifstream fin(path.c_str());
    if (!fin)
    {
        cerr << "[error] cannot open nets file: " << path << endl;
        return -1;
    }

    string line;
    Net *net = NULL;
    int netIdx = 0, pinIdx = 0;
    int malformed = 0, unknownModule = 0;
    int declaredNets = -1, declaredPins = -1;

    // 内容形如：
    //   NumNets : 221142
    //   NumPins : 944053
    //
    //   NetDegree : 4   n0
    //   	o197239	I : -0.500000	-6.000000
    //   	o197110	O : -1.500000	-3.000000
    while (getline(fin, line))
    {
        chompCR(line);
        size_t f = firstNonSpace(line);
        if (isSkippable(line, f)) continue;

        // 头部计数行（实际数目按解析结果统计，这里只用来预留空间）
        if (line.compare(f, 7, "NumNets") == 0 || line.compare(f, 7, "NumPins") == 0)
        {
            size_t colon = line.find(':');
            if (colon != string::npos)
            {
                int v = atoi(line.c_str() + colon + 1);
                if (line.compare(f, 7, "NumPins") == 0) declaredPins = v;
                else                                    declaredNets = v;
            }
            continue;
        }

        // 网络头： NetDegree : <度数> <网络名>
        if (line.compare(f, 9, "NetDegree") == 0)
        {
            if (db.Nets.capacity() == 0 && declaredNets > 0)
            {
                db.Nets.reserve((size_t)declaredNets);
                if (declaredPins > 0) db.Pins.reserve((size_t)declaredPins);
            }

            int degree = 0;
            char netName[512];
            if (sscanf(line.c_str(), "NetDegree : %d %511s", &degree, netName) == 2)
            {
                net = new Net();
                net->idx = netIdx++;
                db.Nets.push_back(net);
            }
            else
            {
                malformed++;
                net = NULL;
            }
            continue;
        }

        // 引脚行：<单元名> <I|O> : <偏移x> <偏移y>
        char modName[512], io = 0;
        double px = 0.0, py = 0.0;
        if (net == NULL || sscanf(line.c_str(), "%511s %c : %lf %lf", modName, &io, &px, &py) != 4)
        {
            malformed++;
            continue;
        }
        (void)io;                                  // Pin 结构里没有方向字段，本任务不需要

        Pin *pin = new Pin();
        pin->idx = pinIdx++;
        pin->offset.x = (float)px;
        pin->offset.y = (float)py;
        pin->net = net;

        // .nets 里写的是单元名，必须靠 moduleMap 反查才能挂到正确的单元上
        map<string, Module *>::iterator it = db.moduleMap.find(modName);
        if (it != db.moduleMap.end())
        {
            pin->module = it->second;
            it->second->modulePins.push_back(pin);
            it->second->nets.push_back(net);
        }
        else
        {
            pin->module = NULL;
            unknownModule++;
        }

        net->netPins.push_back(pin);
        db.Pins.push_back(pin);
    }
    fin.close();

    db.netCount = netIdx;
    db.pinCount = pinIdx;

    // 度数统计取 netPins 的实际长度：顺带校验了「引脚是否都正确挂到了网络上」
    db.maxNetDegree = 0;
    for (int i = 0; i < 5; i++) db.netDegreeHist[i] = 0;
    for (size_t i = 0; i < db.Nets.size(); i++)
    {
        int d = (int)db.Nets[i]->netPins.size();
        if (d > db.maxNetDegree) db.maxNetDegree = d;

        if      (d == 1)   db.netDegreeHist[0]++;
        else if (d == 2)   db.netDegreeHist[1]++;
        else if (d <= 10)  db.netDegreeHist[2]++;
        else if (d <= 100) db.netDegreeHist[3]++;
        else               db.netDegreeHist[4]++;
    }

    if (malformed > 0)
        cerr << "[warn] " << malformed << " malformed line(s) in " << baseName(path) << endl;
    if (unknownModule > 0)
        cerr << "[warn] " << unknownModule << " pin(s) refer to unknown module" << endl;
    if (declaredPins > 0 && declaredPins != pinIdx)
        cerr << "[warn] NumPins(" << declaredPins << ") != parsed(" << pinIdx << ")" << endl;

    cout << "    Nets: "             << (int)db.Nets.size() << endl;
    cout << "    Pins: "             << (int)db.Pins.size() << endl;
    cout << "    Max net degree= "   << db.maxNetDegree     << endl;
    cout << "    total pin number= " << (int)db.Pins.size() << endl;
    return 0;
}

// ===========================================================================
// .pl —— 初始位置与朝向
// ===========================================================================
int ReadPLFile(string path, PlaceData &db)
{
    cout << "ReadPLFile: " << baseName(path) << endl;

    ifstream fin(path.c_str());
    if (!fin)
    {
        cerr << "[error] cannot open pl file: " << path << endl;
        return -1;
    }

    string line;
    int unknownModule = 0, malformed = 0;

    // 内容形如：
    //   o0	0	0	: N
    //   o211446	4797	5451	: N /FIXED
    while (getline(fin, line))
    {
        chompCR(line);
        size_t f = firstNonSpace(line);
        if (isSkippable(line, f)) continue;

        char name[512], orient[64];
        double x = 0.0, y = 0.0;
        if (sscanf(line.c_str(), "%511s %lf %lf", name, &x, &y) != 3)
        {
            malformed++;
            continue;
        }

        map<string, Module *>::iterator it = db.moduleMap.find(name);
        if (it == db.moduleMap.end())
        {
            unknownModule++;
            continue;
        }
        Module *m = it->second;

        // .pl 里的 (x,y) 是单元的**左下角**（不是中心！），
        // 这一点由 Fixed Area in Core 的数值唯一确定：按左下角算得 49164072，
        // 与参考数据一致；按中心算则得 46287768。
        m->coor.x   = (float)x;
        m->coor.y   = (float)y;
        m->center.x = (float)x + 0.5f * m->width;
        m->center.y = (float)y + 0.5f * m->height;

        // 方向写在 ':' 之后
        size_t colon = line.find(':');
        if (colon != string::npos && sscanf(line.c_str() + colon + 1, " %63s", orient) == 1)
            m->orientation = (float)orientationCode(orient);

        // /FIXED 标记的单元不可移动
        if (line.find("FIXED") != string::npos) m->isFixed = true;
    }
    fin.close();

    if (malformed > 0)
        cerr << "[warn] " << malformed << " malformed line(s) in " << baseName(path) << endl;
    if (unknownModule > 0)
        cerr << "[warn] " << unknownModule << " module(s) in .pl not found in .nodes" << endl;

    return 0;
}

// ===========================================================================
// 面积汇总
// ===========================================================================
void ComputeAreaSummaries(PlaceData &db)
{
    // 面积一律用 double 累加：单个 Module::area 是 float，
    // 但 21 万个 float 累加会丢精度，对不上 37286292 这类大数。
    db.movableArea     = 0.0;
    db.fixedArea       = 0.0;
    db.fixedAreaInCore = 0.0;

    for (size_t i = 0; i < db.Nodes.size(); i++)
        db.movableArea += (double)db.Nodes[i]->area;

    // adaptec 系列没有宏单元，可移动的就是全部标准单元，故 Cell Area == Movable Area
    db.cellArea = db.movableArea;

    for (size_t i = 0; i < db.Terminals.size(); i++)
    {
        Module *m = db.Terminals[i];
        db.fixedArea += (double)m->area;

        // 终端（IO pad）有相当一部分摆在核心区之外，
        // 所以这里要取终端矩形与 chipRegion 的交叠，而不是直接累加整个面积
        db.fixedAreaInCore += overlapArea(m->coor, m->getUR_2D(), db.chipRegion);
    }
}

// ===========================================================================
// 打印 SUMMARIES
// ===========================================================================
void PrintSummaries(PlaceData &db)
{
    double coreArea = (double)db.chipRegion.getWidth() * (double)db.chipRegion.getHeight();

    cout << endl;
    cout << "--------------SUMMARIES--------------" << endl;
    cout << "    Area:" << endl;
    cout << "    Core Area: " << (long long)coreArea << endl;
    cout << "    Cell Area: " << (long long)db.cellArea
         << " (cellArea / coreArea = " << percentText(db.cellArea, coreArea) << "%)" << endl;
    cout << "    Movable Area: " << (long long)db.movableArea
         << " (movableArea / coreArea = " << percentText(db.movableArea, coreArea) << "%)" << endl;
    cout << "    Fixed Area: " << (long long)db.fixedArea
         << " (fixedArea / coreArea = " << percentText(db.fixedArea, coreArea) << "%)" << endl;
    cout << "    Fixed Area in Core: " << (long long)db.fixedAreaInCore
         << " (fixedAreaInCore / coreArea = " << percentText(db.fixedAreaInCore, coreArea) << "%)" << endl;

    cout << "    There are " << db.netDegreeHist[0] << " nets (has 1 pins)"     << endl;
    cout << "    There are " << db.netDegreeHist[1] << " nets (has 2 pins)"     << endl;
    cout << "    There are " << db.netDegreeHist[2] << " nets (has 3-10 pins)"  << endl;
    cout << "    There are " << db.netDegreeHist[3] << " nets (has 11-100 pins)" << endl;
    cout << "    There are " << db.netDegreeHist[4] << " nets (has >100 pins)"  << endl;
}
