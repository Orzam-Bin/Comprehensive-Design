/**
 * 生成《综合设计 III 中期汇报》PPT。
 *
 * 运行：
 *   cd docs/中期汇报/src
 *   npm install
 *   node make_ppt.js
 *
 * 输出：docs/中期汇报/中期汇报.pptx
 */
const path = require("path");
const PptxGenJS = require("pptxgenjs");

const ROOT = path.resolve(__dirname, "..");
const FIG = (name) => path.join(ROOT, "图集", name);
const OUT = path.join(ROOT, "中期汇报.pptx");

const FONT = "Microsoft YaHei";
const C = {
  navy: "16324F",
  teal: "1F8A8A",
  tealSoft: "E6F2F2",
  gray: "5B6B7A",
  line: "DDE4E9",
  light: "F3F6F8",
  white: "FFFFFF",
  orange: "C77C32",
  watermark: "EEF3F6",
};

const TOTAL = 12;
const W = 13.333;
const H = 7.5;

const pptx = new PptxGenJS();
pptx.layout = "LAYOUT_WIDE";
pptx.author = "综合设计 III 项目组";
pptx.company = "综合设计 III";
pptx.subject = "集成电路布局物理设计工具链中期汇报";
pptx.title = "综合设计 III 中期汇报";
pptx.lang = "zh-CN";
pptx.theme = { headFontFace: FONT, bodyFontFace: FONT, lang: "zh-CN" };

// ---------------------------------------------------------------- helpers
function addHeader(slide, num, title, page) {
  slide.background = { color: C.white };
  slide.addShape(pptx.ShapeType.rect, {
    x: 0.55, y: 0.28, w: 0.07, h: 0.52,
    fill: { color: C.teal }, line: { color: C.teal },
  });
  slide.addText(num, {
    x: 0.75, y: 0.2, w: 0.8, h: 0.28,
    fontSize: 9, bold: true, color: C.teal, charSpacing: 1.5,
    fontFace: FONT, margin: 0,
  });
  slide.addText(title, {
    x: 0.75, y: 0.44, w: 12.0, h: 0.52,
    fontSize: 24, bold: true, color: C.navy,
    fontFace: FONT, margin: 0, valign: "middle",
  });
  slide.addShape(pptx.ShapeType.rect, {
    x: 0.55, y: 1.07, w: 12.23, h: 0.012,
    fill: { color: C.line }, line: { color: C.line },
  });
  slide.addShape(pptx.ShapeType.rect, {
    x: 0.55, y: 7.02, w: 12.23, h: 0.008,
    fill: { color: C.line }, line: { color: C.line },
  });
  slide.addText("综合设计 III · 中期汇报", {
    x: 0.55, y: 7.08, w: 6.0, h: 0.24,
    fontSize: 8, color: C.gray, fontFace: FONT, margin: 0,
  });
  slide.addText(`${String(page).padStart(2, "0")} / ${TOTAL}`, {
    x: 11.3, y: 7.08, w: 1.48, h: 0.24,
    fontSize: 8, color: C.gray, fontFace: FONT, align: "right", margin: 0,
  });
}

function addLabel(slide, text, x, y, w, color = C.teal, size = 12) {
  slide.addText(text, {
    x, y, w, h: 0.3, fontSize: size, bold: true, color,
    fontFace: FONT, margin: 0, valign: "middle",
  });
}

function addCard(slide, x, y, w, h, opts = {}) {
  slide.addShape(pptx.ShapeType.roundRect, {
    x, y, w, h,
    rectRadius: 0.06,
    fill: { color: opts.fill || C.light },
    line: opts.line ? { color: opts.line, width: 0.75 } : { color: opts.fill || C.light },
  });
  if (opts.accent) {
    slide.addShape(pptx.ShapeType.rect, {
      x, y: y + 0.12, w: 0.055, h: h - 0.24,
      fill: { color: opts.accent }, line: { color: opts.accent },
    });
  }
}

function addStat(slide, x, y, w, h, value, label, opts = {}) {
  addCard(slide, x, y, w, h, { fill: opts.fill || C.light, accent: opts.accent || C.teal });
  slide.addText(value, {
    x: x + 0.22, y: y + 0.12, w: w - 0.35, h: 0.55,
    fontSize: opts.valueSize || 24, bold: true, color: opts.valueColor || C.teal,
    fontFace: FONT, margin: 0, valign: "middle",
  });
  slide.addText(label, {
    x: x + 0.22, y: y + 0.68, w: w - 0.35, h: 0.3,
    fontSize: opts.labelSize || 9, color: C.gray, fontFace: FONT, margin: 0,
  });
}

function addBullets(slide, x, y, w, h, items, opts = {}) {
  const size = opts.size || 10.5;
  const color = opts.color || C.gray;
  const gap = opts.gap == null ? 5 : opts.gap;
  const runs = [];
  items.forEach((item, i) => {
    runs.push({
      text: (opts.bullet === false ? "" : "▪  ") + item,
      options: {
        fontSize: size, color, fontFace: FONT,
        breakLine: true, paraSpaceAfter: gap,
        lineSpacingMultiple: opts.lineSpacing || 1.08,
      },
    });
  });
  slide.addText(runs, { x, y, w, h, fontFace: FONT, margin: 0, valign: "top" });
}

function addCaption(slide, text, x, y, w) {
  slide.addText(text, {
    x, y, w, h: 0.24, fontSize: 8.5, color: C.gray,
    fontFace: FONT, align: "center", margin: 0,
  });
}

function addImage(slide, file, x, y, w, h, caption) {
  slide.addImage({ path: FIG(file), x, y, w, h });
  if (caption) addCaption(slide, caption, x, y + h + 0.06, w);
}

function addTable(slide, rows, opts) {
  slide.addTable(rows, {
    x: opts.x, y: opts.y, w: opts.w,
    colW: opts.colW,
    rowH: opts.rowH || 0.4,
    border: { type: "solid", color: C.line, pt: 0.5 },
    fill: { color: C.white },
    color: C.navy,
    fontFace: FONT,
    fontSize: opts.fontSize || 9.5,
    valign: "middle",
    margin: 0.06,
    autoPage: false,
  });
}

function cell(text, opts = {}) {
  return { text: String(text), options: opts };
}

// ---------------------------------------------------------------- slide 1
{
  const s = pptx.addSlide();
  s.background = { color: C.white };
  s.addShape(pptx.ShapeType.rect, {
    x: 0, y: 0, w: 0.22, h: H,
    fill: { color: C.navy }, line: { color: C.navy },
  });
  s.addText("III", {
    x: 9.1, y: 0.75, w: 3.8, h: 4.2,
    fontSize: 190, bold: true, color: C.watermark,
    fontFace: "Arial", margin: 0, align: "center", valign: "middle",
  });
  s.addShape(pptx.ShapeType.rect, {
    x: 1.0, y: 1.34, w: 0.16, h: 0.16,
    fill: { color: C.teal }, line: { color: C.teal },
  });
  s.addText("综合设计 III  ·  中期汇报", {
    x: 1.3, y: 1.25, w: 6.0, h: 0.34,
    fontSize: 12, bold: true, color: C.teal, charSpacing: 2,
    fontFace: FONT, margin: 0,
  });
  s.addText(
    [
      { text: "集成电路布局", options: { fontSize: 40, bold: true, color: C.navy, breakLine: true } },
      { text: "物理设计工具链", options: { fontSize: 40, bold: true, color: C.navy } },
    ],
    { x: 1.0, y: 1.82, w: 9.2, h: 1.55, fontFace: FONT, margin: 0, valign: "top", lineSpacingMultiple: 1.05 }
  );
  s.addText("从 BookShelf 解析到 Abacus 合法化", {
    x: 1.0, y: 3.45, w: 8.0, h: 0.4,
    fontSize: 17, color: C.gray, fontFace: FONT, margin: 0,
  });
  s.addShape(pptx.ShapeType.rect, {
    x: 1.0, y: 4.08, w: 2.35, h: 0.045,
    fill: { color: C.teal }, line: { color: C.teal },
  });
  s.addText("张聚彬  ·  胡丙炳  ·  周勤添  ·  邵裕航", {
    x: 1.0, y: 4.5, w: 8.0, h: 0.34,
    fontSize: 14, color: C.navy, fontFace: FONT, margin: 0,
  });
  s.addText("2026-10-26", {
    x: 1.0, y: 4.92, w: 4.0, h: 0.3,
    fontSize: 11, color: C.gray, fontFace: FONT, margin: 0,
  });
  s.addText("任务 1–7 完成情况", {
    x: 8.6, y: 6.88, w: 4.2, h: 0.3,
    fontSize: 9, color: C.gray, fontFace: FONT, align: "right", margin: 0,
  });
}

// ---------------------------------------------------------------- slide 2
{
  const s = pptx.addSlide();
  addHeader(s, "01", "项目概述", 2);

  addLabel(s, "项目背景", 0.6, 1.3, 6.2, C.teal, 13);
  s.addText(
    "集成电路物理设计的核心环节之一。布局决定标准单元与宏单元在核心区中的位置，直接影响后续布线的拥塞、时序与功耗。",
    {
      x: 0.6, y: 1.68, w: 6.25, h: 1.05,
      fontSize: 11.5, color: C.gray, fontFace: FONT,
      margin: 0, lineSpacingMultiple: 1.28, valign: "top",
    }
  );

  addLabel(s, "项目目标", 0.6, 2.95, 6.2, C.teal, 13);
  const goals = [
    ["01", "统一数据模型：六类文件 → PlaceData"],
    ["02", "完整算法链路：初始布局 → ePlace → Abacus"],
    ["03", "可观察产物：.pl / CSV / PNG / GDSII"],
    ["04", "可验证质量：单元测试 + 独立复核"],
  ];
  const goalRuns = [];
  goals.forEach(([n, t]) => {
    goalRuns.push({ text: n + "   ", options: { fontSize: 11, bold: true, color: C.teal, fontFace: FONT } });
    goalRuns.push({ text: t, options: { fontSize: 11.5, color: C.navy, fontFace: FONT, breakLine: true, paraSpaceAfter: 9 } });
  });
  s.addText(goalRuns, { x: 0.6, y: 3.32, w: 6.25, h: 2.5, fontFace: FONT, margin: 0, valign: "top" });

  addCard(s, 7.1, 1.3, 5.55, 5.5, { fill: C.light });
  addLabel(s, "范围边界", 7.42, 1.5, 4.9, C.navy, 14);
  addLabel(s, "范围内", 7.42, 1.98, 4.9, C.teal, 10);
  addBullets(s, 7.42, 2.28, 4.9, 1.95, [
    "BookShelf 六类文件解析",
    "初始布局 / ePlace 全局布局",
    "可视化 / GDSII 导出",
    "Abacus 合法化",
  ], { size: 10, gap: 3 });

  s.addShape(pptx.ShapeType.rect, {
    x: 7.42, y: 4.36, w: 4.9, h: 0.008,
    fill: { color: C.line }, line: { color: C.line },
  });
  addLabel(s, "范围外", 7.42, 4.52, 4.9, C.gray, 10);
  addBullets(s, 7.42, 4.82, 4.9, 1.6, [
    "DEF / LEF、布线、时钟树、时序/功耗",
    "宏单元模拟退火（数据无可移动宏）",
    "图形界面与并行加速",
  ], { size: 10, gap: 4 });
}

// ---------------------------------------------------------------- slide 3
{
  const s = pptx.addSlide();
  addHeader(s, "02", "中期完成情况总览", 3);

  s.addText(
    [
      { text: "任务 1–7 ", options: { fontSize: 20, bold: true, color: C.navy } },
      { text: "全部完成", options: { fontSize: 20, bold: true, color: C.teal } },
      { text: "，进入收尾阶段", options: { fontSize: 20, bold: true, color: C.navy } },
    ],
    { x: 0.6, y: 1.22, w: 8.0, h: 0.5, fontFace: FONT, margin: 0, valign: "middle" }
  );

  const head = (t) => cell(t, { bold: true, color: C.white, fill: { color: C.navy }, fontSize: 9.5, align: "center" });
  const body = (t, opts = {}) => cell(t, { color: C.navy, fontSize: 9.5, fill: { color: opts.alt ? C.light : C.white }, ...opts });
  const ok = (alt = false) => cell("✓", { color: C.teal, bold: true, fontSize: 12, align: "center", fill: { color: alt ? C.light : C.white } });
  const rows = [
    [head("任务"), head("内容"), head("状态"), head("主要交付物 / 证据")],
    [body("任务 1"), body("远程开发环境"), ok(), body("可编译仓库、远程开发指南")],
    [body("任务 2–3", { alt: true }), body("BookShelf 解析", { alt: true }), ok(true), body("PlaceData、逐字符回归", { alt: true })],
    [body("任务 4"), body("初始布局"), ok(), body("随机 / 聚类 / 二次方程")],
    [body("任务 5", { alt: true }), body("ePlace 全局布局", { alt: true }), ok(true), body("Bin / DCT / NAG、三数据集", { alt: true })],
    [body("任务 6"), body("可视化与 GDSII"), ok(), body("9 张图、KLayout 复核")],
    [body("任务 7", { alt: true }), body("Abacus 合法化", { alt: true }), ok(true), body("零重叠、100% 对齐", { alt: true })],
    [body("收尾"), body("构建、测试、文档"), ok(), body("CTest 4/4、355 条断言")],
  ];
  addTable(s, rows, {
    x: 0.6, y: 1.85, w: 8.15,
    colW: [0.95, 2.35, 0.75, 4.1],
    rowH: 0.43, fontSize: 9.5,
  });

  addStat(s, 9.05, 1.85, 3.7, 1.02, "7 / 7", "任务完成", { valueSize: 25 });
  addStat(s, 9.05, 3.02, 3.7, 1.02, "355", "单元测试断言", { valueSize: 25 });
  addStat(s, 9.05, 4.19, 3.7, 1.02, "19", "份过程文档", { valueSize: 25 });
  addStat(s, 9.05, 5.36, 3.7, 1.02, "3", "公开 benchmark", { valueSize: 25 });

  s.addText("当前：最终文档整理与答辩材料准备。", {
    x: 0.6, y: 6.45, w: 8.15, h: 0.3,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 4
{
  const s = pptx.addSlide();
  addHeader(s, "03", "系统架构", 4);

  addLabel(s, "五层架构，单向依赖", 0.6, 1.28, 4.7, C.navy, 14);
  const layers = [
    ["输入层", "BookShelf 六类文件"],
    ["解析层", "AUX → SCL → Nodes → Nets → PL"],
    ["算法层", "初始布局 / ePlace / Abacus"],
    ["输出层", ".pl / CSV / PNG / GDSII"],
    ["支撑层", "Common / tests / experiments"],
  ];
  const top = 1.82;
  layers.forEach(([name, desc], i) => {
    const y = top + i * 0.84;
    s.addShape(pptx.ShapeType.ellipse, {
      x: 0.6, y: y + 0.07, w: 0.34, h: 0.34,
      fill: { color: C.teal }, line: { color: C.teal },
    });
    s.addText(String(i + 1), {
      x: 0.6, y: y + 0.07, w: 0.34, h: 0.34,
      fontSize: 9, bold: true, color: C.white, fontFace: FONT,
      align: "center", valign: "middle", margin: 0,
    });
    s.addText(name, {
      x: 1.06, y: y, w: 4.1, h: 0.28,
      fontSize: 12, bold: true, color: C.navy, fontFace: FONT, margin: 0,
    });
    s.addText(desc, {
      x: 1.06, y: y + 0.28, w: 4.1, h: 0.42,
      fontSize: 9.3, color: C.gray, fontFace: FONT, margin: 0,
    });
  });

  addImage(s, "图1-系统总体架构.png", 5.55, 1.3, 7.25, 4.49);
  s.addText("所有算法共享 PlaceData；绘图与算法互不依赖，CLI 负责编排。", {
    x: 0.6, y: 6.35, w: 12.2, h: 0.3,
    fontSize: 10.2, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 5
{
  const s = pptx.addSlide();
  addHeader(s, "04", "数据模型与数据流", 5);

  addCard(s, 0.6, 1.3, 4.9, 5.4, { fill: C.light });
  addLabel(s, "核心契约：PlaceData", 0.9, 1.48, 4.35, C.navy, 13);
  const fields = [
    ["Nodes / Terminals", "可移动单元与固定终端"],
    ["Pins / Nets", "引脚与网络"],
    ["SiteRows", "行与 site 信息"],
    ["chipRegion", "核心区域"],
    ["moduleMap", "名字反查表"],
  ];
  const fieldRuns = [];
  fields.forEach(([k, v]) => {
    fieldRuns.push({ text: k, options: { fontSize: 9.5, bold: true, color: C.navy, fontFace: FONT } });
    fieldRuns.push({ text: "   " + v, options: { fontSize: 9.5, color: C.gray, fontFace: FONT, breakLine: true, paraSpaceAfter: 5 } });
  });
  s.addText(fieldRuns, { x: 0.9, y: 1.9, w: 4.35, h: 1.75, fontFace: FONT, margin: 0, valign: "top" });

  s.addShape(pptx.ShapeType.rect, {
    x: 0.9, y: 3.78, w: 4.3, h: 0.008,
    fill: { color: C.line }, line: { color: C.line },
  });
  addLabel(s, "坐标约定", 0.9, 3.95, 4.3, C.teal, 11);
  addBullets(s, 0.9, 4.3, 4.35, 1.55, [
    "Module::coor 是单元左下角",
    "center = coor + (w/2, h/2)",
    "Pin::offset 相对中心，绝对位置 = center + offset",
  ], { size: 9.5, gap: 6 });

  s.addText("注：chipRegion 实际是 core，不含核心区外的 IO pad。", {
    x: 0.9, y: 5.95, w: 4.35, h: 0.5,
    fontSize: 9, color: C.gray, fontFace: FONT, margin: 0, lineSpacingMultiple: 1.1,
  });

  addImage(s, "图2-数据流与独立验证.png", 5.85, 1.3, 6.95, 4.3);
  s.addText("一份模型、四个阶段、多层验证：解析 → 初始布局 → 全局布局 → 合法化；绘图可在任意阶段运行。", {
    x: 5.85, y: 6.0, w: 6.95, h: 0.55,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0, lineSpacingMultiple: 1.15,
  });
}

// ---------------------------------------------------------------- slide 6
{
  const s = pptx.addSlide();
  addHeader(s, "05", "任务 4：初始布局", 6);

  const cards = [
    ["随机布局", "baseline", "核心区均匀撒点，允许重叠；固定种子保证可复现。"],
    ["聚类驱动", "adaptec1 95.5%", "重边匹配粗化 → 簇级二次摆位 → 行内填充。"],
    ["二次方程", "adaptec1 98.0%", "稀疏线性系统 Ax=b，BiCGSTAB 求解，重加权逼近 HPWL。"],
  ];
  const top = 1.3;
  cards.forEach(([name, tag, desc], i) => {
    const y = top + i * 1.63;
    addCard(s, 0.6, y, 4.8, 1.5, { fill: C.light, accent: C.teal });
    s.addText(name, {
      x: 0.9, y: y + 0.14, w: 2.1, h: 0.3,
      fontSize: 13, bold: true, color: C.navy, fontFace: FONT, margin: 0,
    });
    s.addText(tag, {
      x: 2.9, y: y + 0.15, w: 2.3, h: 0.28,
      fontSize: 9.5, bold: true, color: C.teal, fontFace: FONT, align: "right", margin: 0,
    });
    s.addText(desc, {
      x: 0.9, y: y + 0.55, w: 4.25, h: 0.78,
      fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0, lineSpacingMultiple: 1.1,
    });
  });

  addImage(s, "图5-初始布局改善率.png", 5.65, 1.3, 7.1, 3.36, "图 5  二次方程与聚类布局相对随机布局的改善率");

  addCard(s, 5.65, 5.05, 7.1, 1.35, { fill: C.white, line: C.line });
  s.addText(
    [
      { text: "二次方程", options: { bold: true, color: C.teal, fontSize: 11 } },
      { text: "在三数据集均取得最低 HPWL；聚类布局耗时约为二次方程的 1/10，适合快速近似。", options: { color: C.navy, fontSize: 11 } },
    ],
    { x: 5.95, y: 5.2, w: 6.55, h: 1.05, fontFace: FONT, margin: 0, valign: "middle", lineSpacingMultiple: 1.15 }
  );

  s.addText("二次方程结果为任务 5 的主要初值。", {
    x: 0.6, y: 6.45, w: 4.8, h: 0.3,
    fontSize: 9, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 7
{
  const s = pptx.addSlide();
  addHeader(s, "06", "任务 5：ePlace 全局布局", 7);

  addCard(s, 0.6, 1.22, 12.2, 1.05, { fill: C.light });
  s.addText("f(x, y) = Σ WL(e; x, y) + λ · D(x, y)", {
    x: 0.9, y: 1.32, w: 7.6, h: 0.55,
    fontSize: 18, bold: true, color: C.navy, fontFace: FONT, margin: 0, valign: "middle",
  });
  s.addText("WL 线长  ·  D 密度惩罚  ·  λ 动态权重", {
    x: 8.3, y: 1.45, w: 4.2, h: 0.35,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0, align: "right",
  });

  const steps = [
    ["01", "Filler", "按目标密度生成虚拟填充"],
    ["02", "Bin", "512×512 密度网格"],
    ["03", "DCT", "FFTW3 解泊松方程"],
    ["04", "LSE", "可微线长与解析梯度"],
    ["05", "NAG", "前瞻梯度 + 动量更新"],
  ];
  const stepW = 2.18;
  const gap = 0.325;
  steps.forEach(([n, name, desc], i) => {
    const x = 0.6 + i * (stepW + gap);
    addCard(s, x, 2.62, stepW, 1.35, { fill: C.light });
    s.addText(n, {
      x: x + 0.18, y: 2.72, w: 0.55, h: 0.24,
      fontSize: 9, bold: true, color: C.teal, fontFace: FONT, margin: 0,
    });
    s.addText(name, {
      x: x + 0.18, y: 2.96, w: stepW - 0.3, h: 0.3,
      fontSize: 12.5, bold: true, color: C.navy, fontFace: FONT, margin: 0,
    });
    s.addText(desc, {
      x: x + 0.18, y: 3.3, w: stepW - 0.3, h: 0.55,
      fontSize: 9, color: C.gray, fontFace: FONT, margin: 0, lineSpacingMultiple: 1.05,
    });
    if (i < steps.length - 1) {
      s.addText("→", {
        x: x + stepW + 0.02, y: 3.03, w: 0.28, h: 0.3,
        fontSize: 12, bold: true, color: C.teal, fontFace: FONT, align: "center", margin: 0,
      });
    }
  });

  addStat(s, 0.6, 4.35, 3.9, 1.3, "0.100", "thin1 最终 τ（22 轮）", { valueSize: 24 });
  addStat(s, 4.75, 4.35, 3.9, 1.3, "36.9 s", "adaptec1 · 200 轮", { valueSize: 24 });
  addStat(s, 8.9, 4.35, 3.9, 1.3, "86.6 s", "adaptec4 · 200 轮", { valueSize: 24 });

  s.addText("λ 由小到大：先优化线长，再逐步加强密度约束；达到 τ 阈值或最大迭代停止。", {
    x: 0.6, y: 5.95, w: 12.2, h: 0.3,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0,
  });
  s.addText("参数敏感性实验覆盖 λ / γ / targetDensity，结果用于后续参数选择。", {
    x: 0.6, y: 6.28, w: 12.2, h: 0.3,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 8
{
  const s = pptx.addSlide();
  addHeader(s, "07", "任务 6：可视化与 GDSII", 8);

  addImage(s, "图6-ePlace全局布局.png", 0.6, 1.3, 4.55, 4.55, "图 6  adaptec1 的 ePlace 全局布局");

  addLabel(s, "设计要点", 5.55, 1.28, 7.15, C.teal, 13);
  addBullets(s, 5.55, 1.72, 7.15, 2.9, [
    "绘图范围 = 核心区 ∪ 节点/终端外包框，避免裁掉 IO pad",
    "均匀缩放 + Y 轴翻转；节点最小 1 px 保证可辨识",
    "分层渲染：核心区 → 行 → 节点 → 网络 → 密度热力图",
    "C++ 只写 BMP，Pillow 转 PNG；不链接 libpng",
    "GDSII 手写记录：单元层 1 / 宏层 2 / 终端层 3 / 边框 10",
  ], { size: 10.5, gap: 8 });

  addStat(s, 5.55, 4.85, 2.25, 1.05, "9", "张 PNG 图集", { valueSize: 24 });
  addStat(s, 7.95, 4.85, 2.25, 1.05, "0.07 s", "adaptec1 单张绘制", { valueSize: 20 });
  addStat(s, 10.35, 4.85, 2.35, 1.05, "0.26.2", "KLayout 复核版本", { valueSize: 20 });

  s.addText("三数据集 × 原始 / 二次方程 / ePlace 三阶段，共 9 张。", {
    x: 5.55, y: 6.12, w: 7.15, h: 0.3,
    fontSize: 9, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 9
{
  const s = pptx.addSlide();
  addHeader(s, "08", "任务 7：Abacus 合法化", 9);

  addLabel(s, "四步几何修正", 0.6, 1.28, 5.0, C.navy, 13);
  const steps = [
    ["行 / 自由段", "扣除固定终端；adaptec1 得到 10,792 段"],
    ["候选行 / 段", "最近行 ±8；每行取 4 个最近可行段"],
    ["clump 二次优化", "p* = Σ(x_i0 − offset_i) / k，投影到 site 与段边界"],
    ["避障与指标", "终端零重叠、100% 对齐、越界 0"],
  ];
  const top = 1.78;
  steps.forEach(([name, desc], i) => {
    const y = top + i * 1.1;
    s.addShape(pptx.ShapeType.ellipse, {
      x: 0.6, y: y + 0.03, w: 0.32, h: 0.32,
      fill: { color: C.teal }, line: { color: C.teal },
    });
    s.addText(String(i + 1), {
      x: 0.6, y: y + 0.03, w: 0.32, h: 0.32,
      fontSize: 9, bold: true, color: C.white, fontFace: FONT, align: "center", valign: "middle", margin: 0,
    });
    s.addText(name, {
      x: 1.05, y: y, w: 4.55, h: 0.28,
      fontSize: 11.5, bold: true, color: C.navy, fontFace: FONT, margin: 0,
    });
    s.addText(desc, {
      x: 1.05, y: y + 0.29, w: 4.55, h: 0.52,
      fontSize: 9.2, color: C.gray, fontFace: FONT, margin: 0, lineSpacingMultiple: 1.05,
    });
  });

  addImage(s, "图7-合法化前后对比.png", 5.85, 1.3, 6.9, 3.58, "图 7  adaptec1 合法化前后对比");

  addStat(s, 5.85, 5.28, 2.12, 1.0, "0", "重叠面积", { valueSize: 24 });
  addStat(s, 8.12, 5.28, 2.12, 1.0, "100%", "行 / site 对齐", { valueSize: 22 });
  addStat(s, 10.39, 5.28, 2.36, 1.0, "22.2 s", "adaptec1 合法化", { valueSize: 22 });

  s.addText("adaptec4：36,381 个自由段，合法化 40.2 s。", {
    x: 0.6, y: 6.42, w: 5.0, h: 0.3,
    fontSize: 9, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 10
{
  const s = pptx.addSlide();
  addHeader(s, "09", "质量保证", 10);

  addImage(s, "图4-测试V模型.png", 0.6, 1.3, 6.0, 3.72);

  addLabel(s, "355 条断言，4 个测试目标", 6.9, 1.26, 5.8, C.navy, 13);
  const head = (t) => cell(t, { bold: true, color: C.white, fill: { color: C.navy }, fontSize: 9.5, align: "center" });
  const body = (t, opts = {}) => cell(t, { color: C.navy, fontSize: 9.5, fill: { color: opts.alt ? C.light : C.white }, ...opts });
  addTable(s, [
    [head("目标"), head("断言"), head("覆盖内容")],
    [body("task4"), body("60", { align: "center" }), body("HPWL / 初始布局")],
    [body("task5", { alt: true }), body("72", { align: "center", alt: true }), body("DCT / 密度 / 梯度", { alt: true })],
    [body("task6"), body("95", { align: "center" }), body("变换 / 渲染 / GDSII")],
    [body("task7", { alt: true }), body("128", { align: "center", alt: true }), body("行段 / clump / 指标", { alt: true })],
  ], {
    x: 6.9, y: 1.7, w: 5.65,
    colW: [1.25, 0.9, 3.5],
    rowH: 0.38, fontSize: 9.5,
  });

  addLabel(s, "独立复核", 6.9, 4.2, 5.8, C.teal, 12);
  addBullets(s, 6.9, 4.55, 5.8, 1.7, [
    "Python 重算 HPWL、密度与合法化几何",
    "scipy 对照 DCT；Pillow 复核绘图元数据",
    "KLayout 0.26.2 独立解析 GDSII",
  ], { size: 9.5, gap: 5 });

  s.addText("课堂测试 1 默认输出逐字符回归 PASS；三数据集 --check 全部通过。", {
    x: 0.6, y: 6.35, w: 12.2, h: 0.3,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 11
{
  const s = pptx.addSlide();
  addHeader(s, "10", "进度与后续计划", 11);

  const labels = ["任务 1", "任务 2–3", "任务 4", "任务 5", "任务 6", "任务 7", "中期"];
  const startX = 0.95;
  const stepX = 1.92;
  s.addShape(pptx.ShapeType.rect, {
    x: startX, y: 2.08, w: stepX * (labels.length - 1), h: 0.018,
    fill: { color: C.line }, line: { color: C.line },
  });
  labels.forEach((label, i) => {
    const cx = startX + i * stepX;
    const isCurrent = i === labels.length - 1;
    s.addShape(pptx.ShapeType.ellipse, {
      x: cx - 0.14, y: 1.94, w: 0.28, h: 0.28,
      fill: { color: isCurrent ? C.white : C.teal },
      line: { color: isCurrent ? C.orange : C.teal, width: isCurrent ? 2 : 1 },
    });
    if (!isCurrent) {
      s.addText("✓", {
        x: cx - 0.14, y: 1.94, w: 0.28, h: 0.28,
        fontSize: 8, bold: true, color: C.white, fontFace: FONT,
        align: "center", valign: "middle", margin: 0,
      });
    }
    s.addText(label, {
      x: cx - 0.8, y: 2.32, w: 1.6, h: 0.26,
      fontSize: 9.5, bold: isCurrent, color: isCurrent ? C.orange : C.navy,
      fontFace: FONT, align: "center", margin: 0,
    });
  });

  addCard(s, 0.6, 3.2, 5.9, 2.75, { fill: C.light });
  addLabel(s, "已完成", 0.9, 3.38, 5.3, C.teal, 13);
  addBullets(s, 0.9, 3.78, 5.3, 1.9, [
    "任务 1–7 功能与三数据集实验",
    "构建、CTest、课堂测试回归",
    "19 份过程文档与项目总结",
  ], { size: 10.5, gap: 8 });

  addCard(s, 6.85, 3.2, 5.9, 2.75, { fill: C.light });
  addLabel(s, "后续", 7.15, 3.38, 5.3, C.navy, 13);
  addBullets(s, 7.15, 3.78, 5.3, 1.9, [
    "中期 PPT 与演讲文稿",
    "ePlace 参数与迭代轮数调优",
    "合法化目标加入轻量线长项",
    "CI 与更多 benchmark 验证",
  ], { size: 10.5, gap: 6 });

  s.addText("当前：最终文档整理与答辩准备。", {
    x: 0.6, y: 6.35, w: 12.2, h: 0.3,
    fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- slide 12
{
  const s = pptx.addSlide();
  s.background = { color: C.white };
  s.addShape(pptx.ShapeType.rect, {
    x: 0, y: 0, w: 0.22, h: H,
    fill: { color: C.navy }, line: { color: C.navy },
  });
  s.addText("一条完整的布局工具链已经跑通", {
    x: 1.0, y: 1.45, w: 10.6, h: 0.8,
    fontSize: 30, bold: true, color: C.navy, fontFace: FONT, margin: 0, valign: "middle",
  });
  s.addShape(pptx.ShapeType.rect, {
    x: 1.0, y: 2.45, w: 2.35, h: 0.045,
    fill: { color: C.teal }, line: { color: C.teal },
  });

  const cards = [
    ["功能完整", "解析 → 初始布局 → 全局布局 → 可视化 → 合法化"],
    ["质量可验证", "355 条断言 + 课堂回归 + 独立复核"],
    ["结果可复现", "固定种子、固定顺序、脚本化实验"],
  ];
  cards.forEach(([title, desc], i) => {
    const x = 1.0 + i * 3.72;
    addCard(s, x, 3.0, 3.42, 1.55, { fill: C.light, accent: C.teal });
    s.addText(title, {
      x: x + 0.25, y: 3.18, w: 3.0, h: 0.35,
      fontSize: 13, bold: true, color: C.navy, fontFace: FONT, margin: 0,
    });
    s.addText(desc, {
      x: x + 0.25, y: 3.62, w: 3.0, h: 0.75,
      fontSize: 9.5, color: C.gray, fontFace: FONT, margin: 0, lineSpacingMultiple: 1.1,
    });
  });

  s.addText("谢谢，请各位老师批评指正", {
    x: 1.0, y: 5.2, w: 8.0, h: 0.5,
    fontSize: 18, bold: true, color: C.teal, fontFace: FONT, margin: 0,
  });
  s.addText("张聚彬  ·  胡丙炳  ·  周勤添  ·  邵裕航", {
    x: 1.0, y: 5.85, w: 8.0, h: 0.3,
    fontSize: 11, color: C.gray, fontFace: FONT, margin: 0,
  });
  s.addText("2026-10-26", {
    x: 1.0, y: 6.2, w: 4.0, h: 0.28,
    fontSize: 10, color: C.gray, fontFace: FONT, margin: 0,
  });
}

// ---------------------------------------------------------------- write
pptx.writeFile({ fileName: OUT }).then((file) => {
  console.log("written:", file);
}).catch((err) => {
  console.error(err);
  process.exit(1);
});
