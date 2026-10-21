#!/usr/bin/env bash
#
# 任务6：三数据集 × 三阶段批量出图 + 独立复核
#
# 用法：
#   bash code/experiments/scripts/run_task6.sh              # 生成全部图
#   bash code/experiments/scripts/run_task6.sh --check      # 只检查已有图
#
# 环境变量：
#   TASK6_STAGES="pl quad eplace"        # 可只跑部分阶段
#   TASK6_GDS=1                          # 同时导出 GDSII（可选，体积较大）
#
# 输出：
#   code/experiments/figures/task6/{dataset}_{stage}.png
#   code/experiments/figures/task6/bmp/...          中间 BMP（不入库）
#   code/experiments/results/task6_summary.csv
#   code/experiments/results/task6_meta/...         绘图元数据
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXP="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$EXP/.." && pwd)"
CODE="$ROOT"
BIN="$ROOT/build/myplace"
DATA="$ROOT/data/BookShelf"

OUT="$EXP/figures/task6"
BMP="$OUT/bmp"
META="$EXP/results/task6_meta"
PLACE="$EXP/results/placements"
LOGS="$EXP/logs"
CSV="$EXP/results/task6_summary.csv"

DATASETS=(thin1 adaptec1 adaptec4)
read -r -a STAGES <<< "${TASK6_STAGES:-pl quad eplace}"

if [ ! -x "$BIN" ]; then
    echo "找不到 $BIN，请先构建：" >&2
    echo "  cmake -S \"$CODE\" -B \"$CODE/build\" && cmake --build \"$CODE/build\" -j4" >&2
    exit 2
fi

mkdir -p "$OUT" "$BMP" "$META" "$PLACE" "$LOGS"

check_outputs() {
    local missing=0
    for ds in "${DATASETS[@]}"; do
        for stage in "${STAGES[@]}"; do
            local png="$OUT/${ds}_${stage}.png"
            if [ ! -s "$png" ]; then
                echo "[check] 缺少或为空: $png" >&2
                missing=$((missing + 1))
                continue
            fi
            local meta="$META/${ds}_${stage}.meta"
            local bmp="$BMP/${ds}_${stage}.bmp"
            if [ -s "$meta" ] && [ -s "$bmp" ]; then
                local plfile="$PLACE/${ds}_${stage}.pl"
                if [ "$stage" = "pl" ]; then
                    plfile="$DATA/$ds/$ds.pl"
                fi
                if [ -s "$plfile" ]; then
                    python3 "$HERE/verify_task6.py" \
                        "$DATA/$ds" "$ds" "$plfile" "$meta" "$bmp" >/dev/null
                fi
            fi
            echo "[check] OK $png"
        done
    done
    if [ "$missing" -ne 0 ]; then
        echo "[check] $missing 张图缺失" >&2
        return 1
    fi
}

if [ "${1:-}" = "--check" ]; then
    check_outputs
    exit $?
fi

echo "dataset,stage,image_w,image_h,scale,plot_time_s,file_bytes" > "$CSV"

for ds in "${DATASETS[@]}"; do
    width=1600
    if [ "$ds" = "adaptec4" ]; then
        width=3200
    fi

    for stage in "${STAGES[@]}"; do
        bmp="$BMP/${ds}_${stage}.bmp"
        png="$OUT/${ds}_${stage}.png"
        meta="$META/${ds}_${stage}.meta"
        log="$LOGS/task6_${ds}_${stage}.log"

        plfile=""
        if [ "$stage" = "pl" ]; then
            plfile="$DATA/$ds/$ds.pl"
            args=("$ds/$ds.aux"
                  --plot "$bmp" --plot-meta "$meta"
                  --plot-width "$width" --plot-stage "$stage")
        elif [ "$stage" = "quad" ]; then
            plfile="$PLACE/${ds}_quad.pl"
            if [ -s "$plfile" ]; then
                args=("$ds/$ds.aux" --plot-from "$plfile"
                      --plot "$bmp" --plot-meta "$meta"
                      --plot-width "$width" --plot-stage "$stage")
            else
                args=("$ds/$ds.aux" --quad --save "$plfile"
                      --plot "$bmp" --plot-meta "$meta"
                      --plot-width "$width" --plot-stage "$stage")
            fi
        elif [ "$stage" = "eplace" ]; then
            plfile="$PLACE/${ds}_eplace.pl"
            if [ -s "$plfile" ]; then
                args=("$ds/$ds.aux" --plot-from "$plfile"
                      --plot "$bmp" --plot-meta "$meta"
                      --plot-width "$width" --plot-stage "$stage")
            else
                quadpl="$PLACE/${ds}_quad.pl"
                if [ ! -s "$quadpl" ]; then
                    echo "[$ds] 先生成二次方程初值 ..."
                    ( cd "$DATA" && "$BIN" "$ds/$ds.aux" --quad --save "$quadpl" ) \
                        >"$LOGS/task6_${ds}_quad_init.log" 2>&1
                fi
                args=("$ds/$ds.aux"
                      --eplace --eplace-init "$quadpl" --max-iter 200
                      --save "$plfile"
                      --plot "$bmp" --plot-meta "$meta"
                      --plot-width "$width" --plot-stage "$stage")
            fi
        else
            echo "未知阶段: $stage" >&2
            exit 2
        fi

        # GDSII 是可选加分项：显式设置 TASK6_GDS=1 才导出
        if [ "${TASK6_GDS:-0}" = "1" ]; then
            args+=(--gds "$OUT/${ds}_${stage}.gds")
        fi

        echo "[$ds/$stage] 绘图 ..."
        ( cd "$DATA" && "$BIN" "${args[@]}" ) >"$log" 2>&1

        img="$(awk '/^image:/{print $2"x"$4}' "$log")"
        scale="$(awk '/^scale:/{print $2}' "$log")"
        secs="$(awk '/^plot_time_s:/{print $2}' "$log")"
        bytes="$(stat -c %s "$bmp")"
        echo "$ds,$stage,${img%x*},${img#*x},$scale,$secs,$bytes" >> "$CSV"

        python3 "$HERE/convert_bmp.py" "$bmp" "$png" >/dev/null
        python3 "$HERE/verify_task6.py" \
            "$DATA/$ds" "$ds" "$plfile" "$meta" "$bmp" >/dev/null
        echo "[$ds/$stage] OK  $png"
    done
done

echo
echo "完成："
echo "  图集: $OUT/*.png"
echo "  CSV : $CSV"
