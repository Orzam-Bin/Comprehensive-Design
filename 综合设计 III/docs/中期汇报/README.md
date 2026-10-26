# 中期汇报材料

| 文件 | 说明 |
|---|---|
| [中期汇报-设计文档.md](中期汇报-设计文档.md) | 中期设计文档：概述、需求、架构、算法、质量、结果、计划 |
| [中期汇报.pptx](中期汇报.pptx) | 12 页答辩 PPT，16:9，学术简洁风格 |
| [中期汇报-演讲文稿.md](中期汇报-演讲文稿.md) | 逐页讲稿 + 时间控制 + 四人分工建议 |
| [预览/](预览/) | 12 页 PNG 预览 + 总览图，VSCode 可直接打开 |
| [图集/](图集/) | 文档与 PPT 使用的 7 张图 |
| [src/make_ppt.js](src/make_ppt.js) | PPT 生成脚本（pptxgenjs） |

## 在虚拟机里查看 PPT

VSCode 不能直接预览 `.pptx`，但可以直接看 PNG：

- 全部页面：[预览/总览.png](预览/总览.png)
- 单页：`预览/01-封面.png` … `预览/12-结论.png`

预览图由 `pptx-preview` + Chromium 渲染，用于检查排版；最终效果以 `.pptx` 为准。若需要 PDF，可在虚拟机内安装 LibreOffice 后转换：

```bash
sudo apt update && sudo apt install -y libreoffice-impress
soffice --headless --convert-to pdf docs/中期汇报/中期汇报.pptx --outdir docs/中期汇报
```

## 重新生成 PPT

```bash
cd docs/中期汇报/src
npm install
npm run build
```

输出为 `docs/中期汇报/中期汇报.pptx`。

## 待补

- 按实际分工替换演讲文稿中的讲者姓名（当前按名单顺序暂排）
