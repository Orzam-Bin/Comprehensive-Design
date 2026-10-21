#!/usr/bin/env bash
#
# 任务5 一键实验：生成/复用任务4 二次方程初值，跑 ePlace，收集 CSV。
#
# 用法：
#   bash code/experiments/scripts/run_task5.sh [MAX_ITER] [BINS] [TARGET_DENSITY]
#
# 默认：MAX_ITER=200, BINS=512, TARGET_DENSITY=0.8
# 200 是任务5 实验报告与任务6/7 文档采用的口径；程序内部默认上限是 500，
# 但这会让 HPWL/τ 与报告中的数字不一致，所以实验脚本默认停在 200。
# 生成物：
#   code/experiments/results/placements/*.pl   布局结果（不入库）
#   code/experiments/results/task5_summary.csv 结果汇总（入库）
#   code/experiments/logs/*.log                运行日志（不入库）

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXP="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$EXP/.." && pwd)"
BIN="$ROOT/build/myplace"
DATA="$ROOT/data/BookShelf"

MAX_ITER="${1:-200}"
BINS="${2:-512}"
TARGET="${3:-0.8}"

OUT="$EXP/results"
PLACEMENTS="$OUT/placements"
LOGS="$EXP/logs"
CSV="$OUT/task5_summary.csv"

mkdir -p "$PLACEMENTS" "$LOGS"

if [ ! -x "$BIN" ]; then
    echo "找不到 $BIN，请先构建：" >&2
    echo "  cmake -S \"$ROOT\" -B \"$ROOT/build\"" >&2
    echo "  cmake --build \"$ROOT/build\" -j4" >&2
    exit 2
fi

# 每次正式实验前清空汇总表，避免重复追加
rm -f "$CSV"

for d in thin1 adaptec1 adaptec4; do
    AUX="$DATA/$d/$d.aux"
    QUAD="$PLACEMENTS/${d}_quad.pl"

    if [ ! -f "$QUAD" ]; then
        echo "[$d] 生成任务4 二次方程初值..."
        "$BIN" "$AUX" --quad --save "$QUAD" \
            > "$LOGS/${d}_quad.log" 2>&1
    fi

    echo "[$d] 运行 ePlace（max_iter=$MAX_ITER, bins=$BINS, target=$TARGET）..."
    "$BIN" "$AUX" \
        --eplace \
        --eplace-init "$QUAD" \
        --bins "$BINS" \
        --target-density "$TARGET" \
        --max-iter "$MAX_ITER" \
        --trace \
        --save "$PLACEMENTS/${d}_eplace.pl" \
        --csv "$CSV" \
        > "$LOGS/${d}_eplace.log" 2>&1

    echo "[$d] 完成。"
done

echo
echo "结果：$CSV"
column -s, -t < "$CSV" 2>/dev/null || cat "$CSV"
