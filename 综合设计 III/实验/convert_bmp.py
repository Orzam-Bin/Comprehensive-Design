#!/usr/bin/env python3
"""把 CImg 输出的 BMP 转成 PNG。

任务6 的 C++ 侧只写 BMP（不链接 libpng）；图集用本脚本转换，
Pillow 只是开发期工具，不参与 C++ 编译链接。

用法：
    python3 convert_bmp.py <in.bmp> <out.png>
"""

import os
import sys


def main():
    if len(sys.argv) != 3:
        print("用法: python3 convert_bmp.py <in.bmp> <out.png>")
        return 2

    src, dst = sys.argv[1], sys.argv[2]

    try:
        from PIL import Image
    except ImportError:
        print("[convert] 需要 Pillow: pip3 install pillow", file=sys.stderr)
        return 2

    try:
        img = Image.open(src).convert("RGB")
        parent = os.path.dirname(dst)
        if parent:
            os.makedirs(parent, exist_ok=True)
        img.save(dst, "PNG", optimize=True)
    except Exception as e:  # noqa: BLE001
        print("[convert] 失败: %s" % e, file=sys.stderr)
        return 1

    print("[convert] %s -> %s" % (src, dst))
    return 0


if __name__ == "__main__":
    sys.exit(main())
