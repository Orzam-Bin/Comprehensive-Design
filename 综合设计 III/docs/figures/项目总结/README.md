# 项目总结报告图集

本目录放《项目总结报告》的示意图，全部由 Python 脚本本地生成，不依赖网站或额外工具。

## 文件

```text
项目总结/
├── src/make_diagrams.py     # 绘图脚本（matplotlib）
└── png/                     # 输出：PNG 300 DPI，白底
    ├── 图3-1_系统总体架构.png
    ├── 图3-2_数据流与独立验证.png
    ├── 图3-3_任务4-7算法链路.png
    ├── 图5-1_测试V模型.png
    └── 图7-1_Git工作流.png
```

## 重新生成

```bash
python3 docs/figures/项目总结/src/make_diagrams.py
```

脚本使用 `Noto Sans CJK JP`（覆盖简体中文）与 matplotlib；不需要安装 draw.io、Mermaid、Graphviz 或 Chromium。

## 插入 docx

- 直接插入 `png/` 下的 PNG；
- 建议宽度 15–16 cm，保持宽高比；
- 图题放在图下方，例如“图 3-1 系统总体架构”；
- 如需改图，改 `src/make_diagrams.py` 后重跑，不要手工改 PNG。

实验数据图（HPWL/τ、合法化对比、性能等）在
`code/experiments/figures/`，由各任务的 `plot_*.py` 生成。
