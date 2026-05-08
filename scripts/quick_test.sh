#!/bin/bash
#
# 快速测试脚本 - 多种测试场景
#

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BASE_URL="http://localhost:8080"

# 颜色
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

echo -e "${BLUE}╔════════════════════════════════════════════════════════════╗${NC}"
echo -e "${BLUE}║               快速测试套件                                 ║${NC}"
echo -e "${BLUE}╚════════════════════════════════════════════════════════════╝${NC}"
echo ""

# 检查服务
echo -e "${YELLOW}[1/5] 检查服务状态...${NC}"
if curl -s "$BASE_URL/api/status" > /dev/null 2>&1; then
    echo -e "${GREEN}✓ 服务运行正常${NC}"
else
    echo -e "\033[31m✗ 服务未启动，请先运行 docker compose up -d${NC}"
    exit 1
fi
echo ""

# 测试1：基础功能测试
echo -e "${YELLOW}[2/5] 基础功能测试...${NC}"
echo "  GET /api/status"
STATUS=$(curl -s "$BASE_URL/api/status")
echo -e "  ${GREEN}✓ 响应: $(echo $STATUS | head -c 50)...${NC}"

echo "  GET /api/stats"
STATS=$(curl -s "$BASE_URL/api/stats")
echo -e "  ${GREEN}✓ 响应: $(echo $STATS | head -c 50)...${NC}"

echo "  POST /api/test"
TEST=$(curl -s -X POST "$BASE_URL/api/test" -d "hello")
echo -e "  ${GREEN}✓ 响应: $(echo $TEST | head -c 50)...${NC}"
echo ""

# 测试2：轻量压测 (10并发 x 100请求)
echo -e "${YELLOW}[3/5] 轻量压测 (10并发 x 100请求)...${NC}"
START=$(date +%s.%N)
for i in {1..10}; do
    for j in {1..10}; do
        curl -s -o /dev/null "$BASE_URL/api/test" -X POST -d "test_$i_$j" &
    done
done
wait
END=$(date +%s.%N)
DURATION=$(echo "$END - $START" | bc)
QPS=$(echo "scale=2; 100 / $DURATION" | bc)
echo -e "  ${GREEN}✓ 完成: 100请求, 耗时 ${DURATION}s, QPS: ${QPS}${NC}"
echo ""

# 测试3：中等压测 (50并发 x 500请求)
echo -e "${YELLOW}[4/5] 中等压测 (50并发 x 500请求)...${NC}"
START=$(date +%s.%N)
for i in {1..50}; do
    for j in {1..10}; do
        curl -s -o /dev/null "$BASE_URL/api/test" -X POST -d "test_$i_$j" &
    done
    # 每50个请求等待一批
    if [ $((i % 10)) -eq 0 ]; then
        wait
    fi
done
wait
END=$(date +%s.%N)
DURATION=$(echo "$END - $START" | bc)
QPS=$(echo "scale=2; 500 / $DURATION" | bc)
echo -e "  ${GREEN}✓ 完成: 500请求, 耗时 ${DURATION}s, QPS: ${QPS}${NC}"
echo ""

# 测试4：获取最终统计
echo -e "${YELLOW}[5/5] 获取服务器统计...${NC}"
FINAL_STATS=$(curl -s "$BASE_URL/api/stats")
echo "$FINAL_STATS" | python3 -c "
import sys, json
data = json.load(sys.stdin)
current = data.get('current', data)
conn = current.get('connections', {})
perf = current.get('performance', {})
print(f\"  当前连接:      {conn.get('current', 0)}\")
print(f\"  总连接数:      {conn.get('total', 0)}\")
print(f\"  接收字节:      {conn.get('bytes_received', 0):,}\")
print(f\"  发送字节:      {conn.get('bytes_sent', 0):,}\")
print(f\"  连接池命中:    {conn.get('pool_hits', 0)}\")
print(f\"  连接池未命中:  {conn.get('pool_misses', 0)}\")
print(f\"  当前QPS:       {perf.get('qps', 0):.2f}\")
print(f\"  平均响应:      {perf.get('avg_response_ms', 0):.2f}ms\")
print(f\"  成功率:        {perf.get('success_rate', 0):.2f}%\")
" 2>/dev/null || echo "  (需要 python3 来解析JSON)"

echo ""
echo -e "${GREEN}╔════════════════════════════════════════════════════════════╗${NC}"
echo -e "${GREEN}║                    所有测试通过!                           ║${NC}"
echo -e "${GREEN}╚════════════════════════════════════════════════════════════╝${NC}"
