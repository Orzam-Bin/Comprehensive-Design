#!/usr/bin/env bash
#
# 任务7：三数据集 Abacus 合法化 + 前后对比图 + 独立复核
#
# 用法：
#   bash code/experiments/scripts/run_task7.sh              # 生成全部结果
#   bash code/experiments/scripts/run_task7.sh --check      # 只检查已有结果
#
# 环境变量：
#   TASK7_DATASETS="thin1 adaptec1 adaptec4"   # 可只跑部分数据集
#   TASK7_YWEIGHT=1.0                           # 传给 --legalize-y-weight
#
# 输出：
#   code/experiments/results/placements/{ds}_legal.pl
#   code/experiments/results/task7_summary.csv
#   code/experiments/results/task7_meta/{ds}_{stage}.meta
#   code/experiments/figures/task7/{ds}_before.png
#   code/experiments/figures/task7/{ds}_legal.png
#   code/experiments/figures/task7/{ds}_compare.png
#   code/experiments/figures/task7/task7_hpwl.png / task7_displacement.png
#   code/experiments/logs/task7_{ds}.log
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXP="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$EXP/.." && pwd)"
CODE="$ROOT"
BIN="$ROOT/build/myplace"
DATA="$ROOT/data/BookShelf"

OUT="$EXP/figures/task7"
BMP="$OUT/bmp"
META="$EXP/results/task7_meta"
PLACE="$EXP/results/placements"
LOGS="$EXP/logs"
CSV="$EXP/results/task7_summary.csv"

DATASETS=(thin1 adaptec1 adaptec4)
if [ -n "${TASK7_DATASETS:-}" ]; then
    read -r -a DATASETS <<< "$TASK7_DATASETS"
fi
YWEIGHT="${TASK7_YWEIGHT:-1.0}"

if [ ! -x "$BIN" ]; then
    echo "找不到 $BIN，请先构建：" >&2
    echo "  cmake -S \"$CODE\" -B \"$CODE/build\" && cmake --build \"$CODE/build\" -j4" >&2
    exit 2
fi

mkdir -p "$OUT" "$BMP" "$META" "$PLACE" "$LOGS"

check_outputs() {
    local missing=0
    for ds in "${DATASETS[@]}"; do
        local ok=1
        local legal="$OUT/${ds}_legal.png"
        local before="$OUT/${ds}_before.png"
        local compare="$OUT/${ds}_compare.png"
        for f in "$legal" "$before" "$compare"; do
            if [ ! -s "$f" ]; then
                echo "[check] 缺少或为空: $f" >&2
                ok=0
            fi
        done
        if [ -s "$PLACE/${ds}_legal.pl" ] && [ -s "$PLACE/${ds}_eplace.pl" ]; then
            if ! python3 "$HERE/verify_task7.py" \
                "$DATA/$ds" "$ds" \
                "$PLACE/${ds}_eplace.pl" "$PLACE/${ds}_legal.pl" "$CSV"; then
                echo "[check] verify 失败: $ds" >&2
                ok=0
            fi
        else
            echo "[check] 缺少布局结果: $PLACE/${ds}_eplace.pl 或 ${ds}_legal.pl" >&2
            ok=0
        fi
        if [ "$ok" -eq 1 ]; then
            echo "[check] OK $ds"
        else
            missing=$((missing + 1))
        fi
    done
    if [ "$missing" -ne 0 ]; then
        echo "[check] $missing 个数据集缺失/失败" >&2
        return 1
    fi
}

if [ "${1:-}" = "--check" ]; then
    check_outputs
    exit $?
fi

# 只重跑部分数据集时，保留 CSV 里其他数据集的行；全集重跑则全部清空。
# （placements/ 被 .gitignore 忽略，但 task7_summary.csv 是入库的。）
if [ -s "$CSV" ]; then
    python3 - "$CSV" "${DATASETS[@]}" <<'PY'
import csv
import sys

path = sys.argv[1]
keep = set(sys.argv[2:])
with open(path) as f:
    rows = list(csv.DictReader(f))
    fields = list(rows[0].keys()) if rows else []
if fields:
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, lineterminator="\n")
        w.writeheader()
        for r in rows:
            if r.get("dataset") not in keep:
                w.writerow(r)
PY
fi

for ds in "${DATASETS[@]}"; do
    width=1600
    if [ "$ds" = "adaptec4" ]; then
        width=3200
    fi

    input="$PLACE/${ds}_eplace.pl"
    legal="$PLACE/${ds}_legal.pl"
    log="$LOGS/task7_${ds}.log"

    # 没有 ePlace 结果时先生成（与任务6 的批量脚本同一口径）
    if [ ! -s "$input" ]; then
        quad="$PLACE/${ds}_quad.pl"
        if [ ! -s "$quad" ]; then
            echo "[$ds] 先生成二次方程初值 ..."
            ( cd "$DATA" && "$BIN" "$ds/$ds.aux" --quad --save "$quad" ) \
                >"$LOGS/task7_${ds}_quad_init.log" 2>&1
        fi
        echo "[$ds] 先生成 ePlace 结果 ..."
        ( cd "$DATA" && "$BIN" "$ds/$ds.aux" \
            --eplace --eplace-init "$quad" --max-iter 200 \
            --save "$input" ) >"$LOGS/task7_${ds}_eplace_init.log" 2>&1
    fi

    before_bmp="$BMP/${ds}_before.bmp"
    legal_bmp="$BMP/${ds}_legal.bmp"

    echo "[$ds] 画合法化前 ..."
    ( cd "$DATA" && "$BIN" "$ds/$ds.aux" \
        --plot-from "$input" \
        --plot "$before_bmp" --plot-stage eplace \
        --plot-width "$width" --plot-meta "$META/${ds}_before.meta" ) \
        >"$LOGS/task7_${ds}_plot_before.log" 2>&1

    echo "[$ds] 合法化 ..."
    ( cd "$DATA" && "$BIN" "$ds/$ds.aux" \
        --plot-from "$input" \
        --legalize --legalize-y-weight "$YWEIGHT" \
        --save "$legal" --legalize-csv "$CSV" \
        --plot "$legal_bmp" --plot-stage legal \
        --plot-width "$width" --plot-meta "$META/${ds}_legal.meta" ) \
        >"$log" 2>&1

    python3 "$HERE/convert_bmp.py" "$before_bmp" "$OUT/${ds}_before.png" >/dev/null
    python3 "$HERE/convert_bmp.py" "$legal_bmp"  "$OUT/${ds}_legal.png"  >/dev/null
    python3 "$HERE/plot_task7.py" compare \
        "$OUT/${ds}_before.png" "$OUT/${ds}_legal.png" \
        "$OUT/${ds}_compare.png" "$ds"

    echo "[$ds] 独立复核 ..."
    python3 "$HERE/verify_task7.py" \
        "$DATA/$ds" "$ds" "$input" "$legal" "$CSV"

    echo "[$ds] OK"
done

echo
echo "[summary] 绘制汇总图 ..."
python3 "$HERE/plot_task7.py" summary

echo
echo "完成："
echo "  合法化结果: $PLACE/*_legal.pl"
echo "  指标 CSV  : $CSV"
echo "  图集      : $OUT/*.png"
echo "  日志      : $LOGS/task7_*.log"
