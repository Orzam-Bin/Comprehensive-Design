#!/usr/bin/env bash
#
# 验证任务3 的 BookShelf 解析器输出是否与课堂测试1 的参考输出逐字符一致。
#
# 用法：  bash "综合设计 III/课堂测试/verify.sh"
#
# expect 存在 expected_adaptec1.txt 里（由课堂测试 PDF 的文本层提取）。

set -u

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"   # 课堂测试/
ROOT="$(dirname "$HERE")"                              # 综合设计 III/

CODE="$ROOT/代码实现/v2.0_plot"                        # 代码目录（改名时只改这一行）

BIN="$CODE/build/myplace"
DATA="$ROOT/测试集/BookShelf"
EXPECT="$HERE/expected_adaptec1.txt"
GOT=/tmp/myplace_verify.txt

if [ ! -x "$BIN" ]; then
    echo "找不到可执行文件：$BIN" >&2
    echo "请先构建：" >&2
    echo "  cmake -S \"$CODE\" -B \"$CODE/build\"" >&2
    echo "  cmake --build \"$CODE/build\" -j4" >&2
    exit 2
fi

if [ ! -f "$EXPECT" ]; then
    echo "找不到参考输出：$EXPECT" >&2
    exit 2
fi

# 必须在数据集目录下、并以 adaptec1/adaptec1.aux 作为参数运行：
# ReadAUXFile 会把命令行传进来的路径原样回显，只有这个写法才和参考输出一致。
cd "$DATA" || exit 2

start=$(date +%s%N)
"$BIN" adaptec1/adaptec1.aux > "$GOT" 2>/tmp/myplace_verify.err
rc=$?
end=$(date +%s%N)

echo "退出码   : $rc"
echo "耗时     : $(( (end - start) / 1000000 )) ms（要求 < 10s）"
if [ -s /tmp/myplace_verify.err ]; then
    echo "stderr   : 非空，内容如下"
    sed 's/^/           /' /tmp/myplace_verify.err
else
    echo "stderr   : 空"
fi
echo

if cmp -s "$GOT" "$EXPECT"; then
    echo "✅ PASS：与课堂测试1 参考输出逐字符一致"
    exit 0
else
    echo "❌ FAIL：下面是差异（- 参考 / + 实际）"
    diff -u "$EXPECT" "$GOT"
    exit 1
fi
