#ifndef STATS_COLLECTOR_H
#define STATS_COLLECTOR_H

#include <atomic>
#include <chrono>
#include <mutex>
#include <deque>
#include <string>
#include "http_handler.h"
#include "thread_pool.h"
#include "memory_pool.h"
#include "connection.h"

namespace hcs {

/**
 * 服务器整体统计
 */
struct ServerStats {
    // 基本信息
    std::string status;             // running / stopped
    int64_t uptime;                 // 运行时间(秒)
    std::string startTime;          // 启动时间
    
    // 连接统计
    ConnectionStats connections;
    
    // 线程池统计
    ThreadPoolStats threadPool;
    
    // 内存池统计
    std::vector<MemoryPoolStats> memoryPools;
    
    // 性能指标
    double qps;                     // 每秒请求数
    double avgResponseMs;           // 平均响应时间(ms)
    double successRate;             // 成功率(%)
    
    // 请求统计
    int64_t totalRequests;          // 总请求数
    int64_t successRequests;        // 成功请求数
    int64_t failedRequests;         // 失败请求数
};

/**
 * 统计数据收集器
 * 线程安全的统计数据收集和查询
 */
class StatsCollector {
public:
    static StatsCollector& getInstance();
    
    // 禁止拷贝
    StatsCollector(const StatsCollector&) = delete;
    StatsCollector& operator=(const StatsCollector&) = delete;
    
    /**
     * 初始化
     */
    void init();
    
    /**
     * 记录请求开始
     */
    void recordRequestStart();
    
    /**
     * 记录请求结束
     * @param success 是否成功
     * @param responseTimeMs 响应时间(ms)
     */
    void recordRequestEnd(bool success, double responseTimeMs);
    
    /**
     * 设置线程池引用
     */
    void setThreadPool(ThreadPool* pool) { threadPool_ = pool; }
    
    /**
     * 设置缓冲池引用
     */
    void setBufferPool(BufferPool* pool) { bufferPool_ = pool; }
    
    /**
     * 获取服务器统计
     */
    ServerStats getStats();
    
    /**
     * 获取 QPS 历史数据
     * @param points 数据点数
     */
    std::vector<double> getQpsHistory(size_t points = 60);
    
    /**
     * 获取连接数历史数据
     */
    std::vector<int64_t> getConnectionHistory(size_t points = 60);
    
    /**
     * 生成状态 JSON
     */
    std::string toJson();
    
    /**
     * 生成详细统计 JSON
     */
    std::string toDetailedJson();

private:
    StatsCollector();
    ~StatsCollector() = default;
    
    void calculateQps();
    
    std::chrono::steady_clock::time_point startTime_;
    
    // 请求计数
    std::atomic<int64_t> totalRequests_{0};
    std::atomic<int64_t> successRequests_{0};
    std::atomic<int64_t> failedRequests_{0};
    std::atomic<int64_t> activeRequests_{0};
    
    // 响应时间统计
    std::atomic<double> totalResponseTime_{0};
    std::atomic<int64_t> responseCount_{0};
    
    // QPS 计算
    std::deque<std::pair<std::chrono::steady_clock::time_point, int64_t>> requestHistory_;
    mutable std::mutex historyMutex_;
    
    // 连接数历史
    std::deque<int64_t> connectionHistory_;
    
    // 外部组件引用
    ThreadPool* threadPool_{nullptr};
    BufferPool* bufferPool_{nullptr};
    
    static constexpr size_t MAX_HISTORY_SIZE = 120;  // 保留2分钟历史
};

/**
 * 注册统计 API 路由
 */
void registerStatsRoutes(HttpHandler& handler);

} // namespace hcs

#endif // STATS_COLLECTOR_H
