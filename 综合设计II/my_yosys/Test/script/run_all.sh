#!/bin/bash
# my_yosys 全量测试脚本 (命令行批处理)
# 用法: bash Test/script/run_all.sh
# 从项目根目录运行

set -e

EXE="./x64/Debug/my_yosys.exe"
TEST_DIR="Test"
PASSED=0
FAILED=0
TOTAL=0
FAILED_FILES=""

# 颜色
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m'

echo "============================================"
echo "  my_yosys 全量测试"
echo "============================================"
echo ""

# 收集所有 .v 测试文件
TEST_FILES=$(find "$TEST_DIR" -name "*.v" -type f | sort)
# 动态计算总数
TOTAL_FILES=$(echo "$TEST_FILES" | grep -c '\.v$' || echo 0)

for f in $TEST_FILES; do
    TOTAL=$((TOTAL + 1))
    name=$(basename "$f")
    dir=$(dirname "$f")
    category=$(echo "$dir" | sed 's|Test/||' | sed 's|/|/g')

    printf "[%2d/%d] %-25s %-30s ... " "$TOTAL" "$TOTAL_FILES" "$category" "$name"

    result=$("$EXE" "$f" mine 2>&1)
    if echo "$result" | grep -q "综合+优化成功"; then
        echo -e "${GREEN}PASS${NC}"
        PASSED=$((PASSED + 1))
    else
        echo -e "${RED}FAIL${NC}"
        FAILED=$((FAILED + 1))
        FAILED_FILES="$FAILED_FILES  $f\n"
    fi
done

echo ""
echo "============================================"
printf "  结果: ${GREEN}%d 通过${NC}" "$PASSED"
if [ "$FAILED" -gt 0 ]; then
    printf " / ${RED}%d 失败${NC}" "$FAILED"
fi
echo " / $TOTAL 总计"
echo "============================================"

if [ "$FAILED" -gt 0 ]; then
    echo ""
    echo -e "${RED}失败文件:${NC}"
    echo -e "$FAILED_FILES"
    exit 1
fi
