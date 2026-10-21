#!/usr/bin/env bash
#
# 任务5 参数敏感性实验（adaptec1，50 轮）+ 聚类初值对照（200 轮）。
# 前置：先跑过 `bash code/experiments/scripts/run_task5.sh`，或至少生成
#       code/experiments/results/placements/adaptec1_quad.pl。
#
# 输出：
#   code/experiments/results/task5_sensitivity.csv
#   code/experiments/results/task5_cluster_init.csv

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXP="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$EXP/.." && pwd)"
BIN="$ROOT/build/myplace"
AUX="$ROOT/data/BookShelf/adaptec1/adaptec1.aux"
QUAD="$EXP/results/placements/adaptec1_quad.pl"
OUT="$EXP/results/task5_sensitivity.csv"
CLUSTER_PL="${CLUSTER_PL:-$EXP/results/placements/adaptec1_cluster.pl}"

if [ ! -x "$BIN" ]; then
    echo "找不到 $BIN，请先构建" >&2
    exit 2
fi
if [ ! -f "$QUAD" ]; then
    echo "找不到 $QUAD，请先运行 code/experiments/scripts/run_task5.sh（或手动生成）" >&2
    exit 2
fi
if [ ! -f "$CLUSTER_PL" ]; then
    echo "生成任务4 聚类初值：$CLUSTER_PL"
    "$BIN" "$AUX" --cluster --save "$CLUSTER_PL" >/dev/null 2>&1
fi

mkdir -p "$EXP/results"
echo "case,param,hpwl,tau,iterations,time_s" > "$OUT"

run() {
    local case_name="$1"
    local param="$2"
    shift 2
    local log
    log=$(mktemp)
    "$BIN" "$AUX" --eplace --eplace-init "$QUAD" --bins 512 --max-iter 50 "$@" \
        > "$log" 2>/dev/null
    local hpwl tau its secs
    hpwl=$(grep '^hpwl:' "$log" | tail -1 | awk '{print $2}')
    tau=$(grep '^tau:' "$log" | tail -1 | awk '{print $2}')
    its=$(grep '^iterations:' "$log" | tail -1 | awk '{print $2}')
    secs=$(grep '^time_s:' "$log" | tail -1 | awk '{print $2}')
    echo "$case_name,$param,$hpwl,$tau,$its,$secs" >> "$OUT"
    rm -f "$log"
}

for L in 1e-7 1e-6 1e-5; do
    run lambda "$L" --lambda "$L"
done
for G in 0.03 0.1 0.3; do
    run gamma "$G" --gamma-scale "$G"
done
for T in 0.7 0.8 0.9; do
    run target "$T" --target-density "$T"
done

echo "聚类初值对照（200 轮）..."
"$BIN" "$AUX" --eplace --eplace-init "$CLUSTER_PL" --bins 512 --max-iter 200 \
    --csv "$HERE/results/task5_cluster_init.csv" >/dev/null 2>&1

echo "结果：$OUT 与 $HERE/results/task5_cluster_init.csv"
