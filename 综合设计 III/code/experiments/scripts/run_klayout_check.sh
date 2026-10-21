#!/usr/bin/env bash
#
# 任务6 可选 GDSII 的 KLayout 验收：
#   1. 用 myplace 从缓存的 eplace .pl 导出 GDS；
#   2. 用 KLayout 自带的 Python 数据库 API 加载并核对顶层单元/DBU/层数/bbox。
#
# 需要 PATH 中有 `klayout`（本机安装在 ~/.local/bin/klayout）。
# 生成的大 GDS 放在 code/experiments/figures/task6/gds/，不入库。
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXP="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$EXP/.." && pwd)"
BIN="$ROOT/build/myplace"
DATA="$ROOT/data/BookShelf"
PLACE="$EXP/results/placements"
GDS="$EXP/figures/task6/gds"
LOG="$EXP/results/task6_klayout_check.txt"
SCRIPT="$HERE/klayout_check.py"

if ! command -v klayout >/dev/null 2>&1; then
    echo "找不到 klayout。本机的用户级安装方式见 任务6-使用说明.md §8。" >&2
    exit 2
fi
if [ ! -x "$BIN" ]; then
    echo "找不到 $BIN，请先构建。" >&2
    exit 2
fi

mkdir -p "$GDS" "$(dirname "$LOG")"
: > "$LOG"

for ds in thin1 adaptec1 adaptec4; do
    pl="$PLACE/${ds}_eplace.pl"
    gds="$GDS/${ds}_eplace.gds"
    if [ ! -s "$pl" ]; then
        echo "缺少 $pl；请先运行 bash code/experiments/scripts/run_task6.sh" >&2
        exit 2
    fi

    echo "[$ds] 导出 GDS ..."
    ( cd "$DATA" && "$BIN" "$ds/$ds.aux" --plot-from "$pl" --gds "$gds" ) \
        >/dev/null 2>&1

    echo "[$ds] KLayout 核对 ..."
    klayout -b \
        -rd gds="$gds" \
        -rd data_dir="$DATA/$ds" \
        -rd base="$ds" \
        -rd pl="$pl" \
        -r "$SCRIPT" | tee -a "$LOG"
done

echo
echo "KLayout 核对日志: $LOG"
