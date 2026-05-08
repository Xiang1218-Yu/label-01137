#!/bin/bash
#
# 高并发压力测试脚本
# 使用方法: ./benchmark.sh [并发数] [总请求数] [目标URL]
#

set -e

# 默认参数
CONCURRENCY=${1:-100}
TOTAL_REQUESTS=${2:-1000}
TARGET_URL=${3:-"http://localhost:8080/api/test"}

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

echo -e "${BLUE}╔════════════════════════════════════════════════════════════╗${NC}"
echo -e "${BLUE}║           高并发服务器压力测试工具                         ║${NC}"
echo -e "${BLUE}╚════════════════════════════════════════════════════════════╝${NC}"
echo ""
echo -e "${YELLOW}测试参数:${NC}"
echo -e "  并发数:     ${GREEN}$CONCURRENCY${NC}"
echo -e "  总请求数:   ${GREEN}$TOTAL_REQUESTS${NC}"
echo -e "  目标URL:    ${GREEN}$TARGET_URL${NC}"
echo ""

# 检查服务是否可用
echo -e "${YELLOW}检查服务状态...${NC}"
if ! curl -s -o /dev/null -w "%{http_code}" "$TARGET_URL" | grep -q "200\|201"; then
    echo -e "${RED}错误: 服务不可用，请先启动服务器${NC}"
    exit 1
fi
echo -e "${GREEN}服务正常运行${NC}"
echo ""

# 获取测试前的统计
echo -e "${YELLOW}获取测试前统计...${NC}"
BEFORE_STATS=$(curl -s http://localhost:8080/api/stats)
BEFORE_REQUESTS=$(echo "$BEFORE_STATS" | grep -o '"total_requests":[0-9]*' | cut -d: -f2)
BEFORE_BYTES_RECV=$(echo "$BEFORE_STATS" | grep -o '"bytes_received":[0-9]*' | cut -d: -f2)
BEFORE_BYTES_SENT=$(echo "$BEFORE_STATS" | grep -o '"bytes_sent":[0-9]*' | cut -d: -f2)
echo -e "  测试前请求数: ${BEFORE_REQUESTS:-0}"
echo ""

# 创建临时目录存放结果
TEMP_DIR=$(mktemp -d)
trap "rm -rf $TEMP_DIR" EXIT

# 开始时间
START_TIME=$(date +%s.%N)

echo -e "${YELLOW}开始压力测试...${NC}"
echo ""

# 计算每个并发进程需要发送的请求数
REQUESTS_PER_WORKER=$((TOTAL_REQUESTS / CONCURRENCY))
REMAINING=$((TOTAL_REQUESTS % CONCURRENCY))

# 发起并发请求
for ((i=1; i<=CONCURRENCY; i++)); do
    COUNT=$REQUESTS_PER_WORKER
    if [ $i -le $REMAINING ]; then
        COUNT=$((COUNT + 1))
    fi
    
    (
        SUCCESS=0
        FAIL=0
        TOTAL_TIME=0
        
        for ((j=1; j<=COUNT; j++)); do
            START=$(date +%s.%N)
            HTTP_CODE=$(curl -s -o /dev/null -w "%{http_code}" \
                -X POST \
                -H "Content-Type: application/json" \
                -d "{\"worker\":$i,\"request\":$j,\"timestamp\":$(date +%s%N)}" \
                "$TARGET_URL" 2>/dev/null)
            END=$(date +%s.%N)
            
            ELAPSED=$(echo "$END - $START" | bc)
            TOTAL_TIME=$(echo "$TOTAL_TIME + $ELAPSED" | bc)
            
            if [ "$HTTP_CODE" = "200" ] || [ "$HTTP_CODE" = "201" ]; then
                SUCCESS=$((SUCCESS + 1))
            else
                FAIL=$((FAIL + 1))
            fi
        done
        
        echo "$SUCCESS $FAIL $TOTAL_TIME" > "$TEMP_DIR/worker_$i.result"
    ) &
done

# 显示进度
echo -ne "${BLUE}进度: ${NC}"
DONE=0
while [ $DONE -lt $CONCURRENCY ]; do
    DONE=$(ls -1 "$TEMP_DIR"/*.result 2>/dev/null | wc -l | tr -d ' ')
    PERCENT=$((DONE * 100 / CONCURRENCY))
    echo -ne "\r${BLUE}进度: ${GREEN}$PERCENT%${NC} ($DONE/$CONCURRENCY workers)    "
    sleep 0.1
done

# 等待所有后台进程完成
wait

# 结束时间
END_TIME=$(date +%s.%N)
TOTAL_DURATION=$(echo "$END_TIME - $START_TIME" | bc)

echo ""
echo ""

# 汇总结果
TOTAL_SUCCESS=0
TOTAL_FAIL=0
TOTAL_RESPONSE_TIME=0

for file in "$TEMP_DIR"/*.result; do
    read SUCCESS FAIL TIME < "$file"
    TOTAL_SUCCESS=$((TOTAL_SUCCESS + SUCCESS))
    TOTAL_FAIL=$((TOTAL_FAIL + FAIL))
    TOTAL_RESPONSE_TIME=$(echo "$TOTAL_RESPONSE_TIME + $TIME" | bc)
done

# 获取测试后的统计
AFTER_STATS=$(curl -s http://localhost:8080/api/stats)
AFTER_REQUESTS=$(echo "$AFTER_STATS" | grep -o '"total_requests":[0-9]*' | cut -d: -f2)
AFTER_BYTES_RECV=$(echo "$AFTER_STATS" | grep -o '"bytes_received":[0-9]*' | cut -d: -f2)
AFTER_BYTES_SENT=$(echo "$AFTER_STATS" | grep -o '"bytes_sent":[0-9]*' | cut -d: -f2)
POOL_HITS=$(echo "$AFTER_STATS" | grep -o '"pool_hits":[0-9]*' | cut -d: -f2)
POOL_MISSES=$(echo "$AFTER_STATS" | grep -o '"pool_misses":[0-9]*' | cut -d: -f2)

# 计算统计数据
ACTUAL_REQUESTS=$((AFTER_REQUESTS - BEFORE_REQUESTS))
BYTES_RECV=$((AFTER_BYTES_RECV - BEFORE_BYTES_RECV))
BYTES_SENT=$((AFTER_BYTES_SENT - BEFORE_BYTES_SENT))
QPS=$(echo "scale=2; $TOTAL_SUCCESS / $TOTAL_DURATION" | bc)
AVG_RESPONSE=$(echo "scale=4; $TOTAL_RESPONSE_TIME / ($TOTAL_SUCCESS + $TOTAL_FAIL)" | bc)
AVG_RESPONSE_MS=$(echo "scale=2; $AVG_RESPONSE * 1000" | bc)
SUCCESS_RATE=$(echo "scale=2; $TOTAL_SUCCESS * 100 / ($TOTAL_SUCCESS + $TOTAL_FAIL)" | bc)

# 格式化字节
format_bytes() {
    local bytes=$1
    if [ $bytes -ge 1073741824 ]; then
        echo "$(echo "scale=2; $bytes / 1073741824" | bc) GB"
    elif [ $bytes -ge 1048576 ]; then
        echo "$(echo "scale=2; $bytes / 1048576" | bc) MB"
    elif [ $bytes -ge 1024 ]; then
        echo "$(echo "scale=2; $bytes / 1024" | bc) KB"
    else
        echo "$bytes B"
    fi
}

# 打印结果
echo -e "${BLUE}╔════════════════════════════════════════════════════════════╗${NC}"
echo -e "${BLUE}║                      测试结果报告                          ║${NC}"
echo -e "${BLUE}╠════════════════════════════════════════════════════════════╣${NC}"
echo -e "${BLUE}║${NC} ${YELLOW}请求统计${NC}                                                  ${BLUE}║${NC}"
echo -e "${BLUE}║${NC}   总请求数:        ${GREEN}$((TOTAL_SUCCESS + TOTAL_FAIL))${NC}"
echo -e "${BLUE}║${NC}   成功请求:        ${GREEN}$TOTAL_SUCCESS${NC}"
echo -e "${BLUE}║${NC}   失败请求:        ${RED}$TOTAL_FAIL${NC}"
echo -e "${BLUE}║${NC}   成功率:          ${GREEN}${SUCCESS_RATE}%${NC}"
echo -e "${BLUE}╠════════════════════════════════════════════════════════════╣${NC}"
echo -e "${BLUE}║${NC} ${YELLOW}性能指标${NC}                                                  ${BLUE}║${NC}"
echo -e "${BLUE}║${NC}   总耗时:          ${GREEN}${TOTAL_DURATION}s${NC}"
echo -e "${BLUE}║${NC}   QPS:             ${GREEN}${QPS}${NC} req/s"
echo -e "${BLUE}║${NC}   平均响应时间:    ${GREEN}${AVG_RESPONSE_MS}ms${NC}"
echo -e "${BLUE}╠════════════════════════════════════════════════════════════╣${NC}"
echo -e "${BLUE}║${NC} ${YELLOW}数据传输${NC}                                                  ${BLUE}║${NC}"
echo -e "${BLUE}║${NC}   接收数据:        ${GREEN}$(format_bytes $BYTES_RECV)${NC}"
echo -e "${BLUE}║${NC}   发送数据:        ${GREEN}$(format_bytes $BYTES_SENT)${NC}"
echo -e "${BLUE}╠════════════════════════════════════════════════════════════╣${NC}"
echo -e "${BLUE}║${NC} ${YELLOW}连接池统计${NC}                                                ${BLUE}║${NC}"
echo -e "${BLUE}║${NC}   池命中:          ${GREEN}${POOL_HITS:-0}${NC}"
echo -e "${BLUE}║${NC}   池未命中:        ${YELLOW}${POOL_MISSES:-0}${NC}"
if [ -n "$POOL_HITS" ] && [ -n "$POOL_MISSES" ]; then
    POOL_TOTAL=$((POOL_HITS + POOL_MISSES))
    if [ $POOL_TOTAL -gt 0 ]; then
        HIT_RATE=$(echo "scale=2; $POOL_HITS * 100 / $POOL_TOTAL" | bc)
        echo -e "${BLUE}║${NC}   命中率:          ${GREEN}${HIT_RATE}%${NC}"
    fi
fi
echo -e "${BLUE}╚════════════════════════════════════════════════════════════╝${NC}"
