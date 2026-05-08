#include "stats_collector.h"
#include <sstream>
#include <iomanip>
#include <ctime>

namespace hcs {

StatsCollector& StatsCollector::getInstance() {
    static StatsCollector instance;
    return instance;
}

StatsCollector::StatsCollector()
    : startTime_(std::chrono::steady_clock::now()) {
}

void StatsCollector::init() {
    startTime_ = std::chrono::steady_clock::now();
    totalRequests_.store(0);
    successRequests_.store(0);
    failedRequests_.store(0);
    activeRequests_.store(0);
    totalResponseTime_.store(0);
    responseCount_.store(0);
    
    LOG_INFO("StatsCollector initialized");
}

void StatsCollector::recordRequestStart() {
    activeRequests_.fetch_add(1, std::memory_order_relaxed);
    totalRequests_.fetch_add(1, std::memory_order_relaxed);
    
    // 记录请求时间点用于 QPS 计算
    {
        std::lock_guard<std::mutex> lock(historyMutex_);
        auto now = std::chrono::steady_clock::now();
        requestHistory_.emplace_back(now, totalRequests_.load());
        
        // 清理旧数据
        while (requestHistory_.size() > MAX_HISTORY_SIZE) {
            requestHistory_.pop_front();
        }
        
        // 记录当前连接数
        auto connStats = ConnectionManager::getInstance().getStats();
        connectionHistory_.push_back(connStats.currentConnections);
        while (connectionHistory_.size() > MAX_HISTORY_SIZE) {
            connectionHistory_.pop_front();
        }
    }
}

void StatsCollector::recordRequestEnd(bool success, double responseTimeMs) {
    activeRequests_.fetch_sub(1, std::memory_order_relaxed);
    
    if (success) {
        successRequests_.fetch_add(1, std::memory_order_relaxed);
    } else {
        failedRequests_.fetch_add(1, std::memory_order_relaxed);
    }
    
    // 累加响应时间
    double current = totalResponseTime_.load(std::memory_order_relaxed);
    while (!totalResponseTime_.compare_exchange_weak(current, current + responseTimeMs)) {}
    responseCount_.fetch_add(1, std::memory_order_relaxed);
}

ServerStats StatsCollector::getStats() {
    ServerStats stats;
    
    // 基本信息
    stats.status = "running";
    auto now = std::chrono::steady_clock::now();
    stats.uptime = std::chrono::duration_cast<std::chrono::seconds>(now - startTime_).count();
    
    // 启动时间
    auto startTimeT = std::chrono::system_clock::now() - 
                      std::chrono::duration_cast<std::chrono::system_clock::duration>(now - startTime_);
    auto time = std::chrono::system_clock::to_time_t(startTimeT);
    std::ostringstream ss;
    ss << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S");
    stats.startTime = ss.str();
    
    // 连接统计
    stats.connections = ConnectionManager::getInstance().getStats();
    
    // 线程池统计
    if (threadPool_) {
        stats.threadPool = threadPool_->getStats();
    }
    
    // 内存池统计
    if (bufferPool_) {
        stats.memoryPools = bufferPool_->getStats();
    }
    
    // 请求统计
    stats.totalRequests = totalRequests_.load(std::memory_order_relaxed);
    stats.successRequests = successRequests_.load(std::memory_order_relaxed);
    stats.failedRequests = failedRequests_.load(std::memory_order_relaxed);
    
    // 计算 QPS
    {
        std::lock_guard<std::mutex> lock(historyMutex_);
        if (requestHistory_.size() >= 2) {
            auto& oldest = requestHistory_.front();
            auto& newest = requestHistory_.back();
            double seconds = std::chrono::duration<double>(newest.first - oldest.first).count();
            if (seconds > 0) {
                stats.qps = (newest.second - oldest.second) / seconds;
            }
        }
    }
    
    // 平均响应时间
    int64_t count = responseCount_.load(std::memory_order_relaxed);
    if (count > 0) {
        stats.avgResponseMs = totalResponseTime_.load(std::memory_order_relaxed) / count;
    }
    
    // 成功率
    if (stats.totalRequests > 0) {
        stats.successRate = (stats.successRequests * 100.0) / stats.totalRequests;
    } else {
        stats.successRate = 100.0;
    }
    
    return stats;
}

std::vector<double> StatsCollector::getQpsHistory(size_t points) {
    std::vector<double> result;
    std::lock_guard<std::mutex> lock(historyMutex_);
    
    if (requestHistory_.size() < 2) {
        return result;
    }
    
    size_t step = std::max(size_t(1), requestHistory_.size() / points);
    
    for (size_t i = step; i < requestHistory_.size(); i += step) {
        auto& prev = requestHistory_[i - step];
        auto& curr = requestHistory_[i];
        double seconds = std::chrono::duration<double>(curr.first - prev.first).count();
        if (seconds > 0) {
            result.push_back((curr.second - prev.second) / seconds);
        }
    }
    
    return result;
}

std::vector<int64_t> StatsCollector::getConnectionHistory(size_t points) {
    std::vector<int64_t> result;
    std::lock_guard<std::mutex> lock(historyMutex_);
    
    if (connectionHistory_.empty()) {
        return result;
    }
    
    size_t step = std::max(size_t(1), connectionHistory_.size() / points);
    
    for (size_t i = 0; i < connectionHistory_.size(); i += step) {
        result.push_back(connectionHistory_[i]);
    }
    
    return result;
}

std::string StatsCollector::toJson() {
    auto stats = getStats();
    
    // 连接统计（含字节收发）
    JsonBuilder connJson;
    connJson.add("current", static_cast<int64_t>(stats.connections.currentConnections))
            .add("total", static_cast<int64_t>(stats.connections.totalConnections))
            .add("active", static_cast<int64_t>(stats.connections.activeConnections))
            .add("bytes_received", static_cast<int64_t>(stats.connections.bytesReceived))
            .add("bytes_sent", static_cast<int64_t>(stats.connections.bytesSent))
            .add("pooled", static_cast<int64_t>(stats.connections.pooledConnections))
            .add("pool_hits", static_cast<int64_t>(stats.connections.poolHits))
            .add("pool_misses", static_cast<int64_t>(stats.connections.poolMisses));
    
    JsonBuilder poolJson;
    poolJson.add("total", static_cast<int64_t>(stats.threadPool.totalThreads))
            .add("busy", static_cast<int64_t>(stats.threadPool.busyThreads))
            .add("queue_size", static_cast<int64_t>(stats.threadPool.queueSize));
    
    // 内存池统计
    std::string memoryJson = "{";
    if (!stats.memoryPools.empty()) {
        memoryJson += "\"total_blocks\":" + std::to_string(
            stats.memoryPools[0].totalBlocks + 
            (stats.memoryPools.size() > 1 ? stats.memoryPools[1].totalBlocks : 0) +
            (stats.memoryPools.size() > 2 ? stats.memoryPools[2].totalBlocks : 0)) + ",";
        memoryJson += "\"allocated\":" + std::to_string(
            stats.memoryPools[0].allocatedBlocks + 
            (stats.memoryPools.size() > 1 ? stats.memoryPools[1].allocatedBlocks : 0) +
            (stats.memoryPools.size() > 2 ? stats.memoryPools[2].allocatedBlocks : 0)) + ",";
        memoryJson += "\"free\":" + std::to_string(
            stats.memoryPools[0].freeBlocks + 
            (stats.memoryPools.size() > 1 ? stats.memoryPools[1].freeBlocks : 0) +
            (stats.memoryPools.size() > 2 ? stats.memoryPools[2].freeBlocks : 0));
    } else {
        memoryJson += "\"total_blocks\":0,\"allocated\":0,\"free\":0";
    }
    memoryJson += "}";
    
    JsonBuilder perfJson;
    perfJson.add("qps", stats.qps)
            .add("avg_response_ms", stats.avgResponseMs)
            .add("success_rate", stats.successRate);
    
    JsonBuilder json;
    json.add("status", stats.status)
        .add("uptime", stats.uptime)
        .add("start_time", stats.startTime)
        .addObject("connections", connJson.build())
        .addObject("thread_pool", poolJson.build())
        .addObject("memory_pool", memoryJson)
        .addObject("performance", perfJson.build())
        .add("total_requests", stats.totalRequests)
        .add("success_requests", stats.successRequests)
        .add("failed_requests", stats.failedRequests);
    
    return json.build();
}

std::string StatsCollector::toDetailedJson() {
    auto stats = getStats();
    auto qpsHistory = getQpsHistory(30);
    auto connHistory = getConnectionHistory(30);
    
    // 构建历史数据数组
    std::ostringstream qpsArr;
    qpsArr << "[";
    for (size_t i = 0; i < qpsHistory.size(); ++i) {
        if (i > 0) qpsArr << ",";
        qpsArr << std::fixed << std::setprecision(2) << qpsHistory[i];
    }
    qpsArr << "]";
    
    std::ostringstream connArr;
    connArr << "[";
    for (size_t i = 0; i < connHistory.size(); ++i) {
        if (i > 0) connArr << ",";
        connArr << connHistory[i];
    }
    connArr << "]";
    
    JsonBuilder json;
    json.addObject("current", toJson())
        .addArray("qps_history", qpsArr.str())
        .addArray("connection_history", connArr.str());
    
    return json.build();
}

// ==================== API 路由注册 ====================

void registerStatsRoutes(HttpHandler& handler) {
    // GET /api/status - 服务器状态
    handler.get("/api/status", [](const HttpRequest&, HttpResponse& res) {
        res.setJson(StatsCollector::getInstance().toJson());
    });
    
    // GET /api/stats - 详细统计
    handler.get("/api/stats", [](const HttpRequest&, HttpResponse& res) {
        res.setJson(StatsCollector::getInstance().toDetailedJson());
    });
    
    // GET /api/pool/thread - 线程池状态
    handler.get("/api/pool/thread", [](const HttpRequest&, HttpResponse& res) {
        auto& stats = StatsCollector::getInstance();
        auto serverStats = stats.getStats();
        
        JsonBuilder json;
        json.add("total", static_cast<int64_t>(serverStats.threadPool.totalThreads))
            .add("busy", static_cast<int64_t>(serverStats.threadPool.busyThreads))
            .add("idle", static_cast<int64_t>(serverStats.threadPool.idleThreads))
            .add("queue_size", static_cast<int64_t>(serverStats.threadPool.queueSize))
            .add("completed_tasks", static_cast<int64_t>(serverStats.threadPool.completedTasks));
        
        res.setJson(json.build());
    });
    
    // GET /api/pool/memory - 内存池状态
    handler.get("/api/pool/memory", [](const HttpRequest&, HttpResponse& res) {
        auto& stats = StatsCollector::getInstance();
        auto serverStats = stats.getStats();
        
        std::ostringstream pools;
        pools << "[";
        const char* names[] = {"small", "medium", "large"};
        for (size_t i = 0; i < serverStats.memoryPools.size(); ++i) {
            if (i > 0) pools << ",";
            auto& pool = serverStats.memoryPools[i];
            pools << "{\"name\":\"" << names[i] << "\","
                  << "\"block_size\":" << pool.blockSize << ","
                  << "\"total_blocks\":" << pool.totalBlocks << ","
                  << "\"allocated\":" << pool.allocatedBlocks << ","
                  << "\"free\":" << pool.freeBlocks << ","
                  << "\"total_memory\":" << pool.totalMemory << ","
                  << "\"used_memory\":" << pool.usedMemory << "}";
        }
        pools << "]";
        
        res.setJson("{\"pools\":" + pools.str() + "}");
    });
    
    // GET /api/connections - 连接信息
    handler.get("/api/connections", [](const HttpRequest&, HttpResponse& res) {
        auto connStats = ConnectionManager::getInstance().getStats();
        
        JsonBuilder json;
        json.add("current", static_cast<int64_t>(connStats.currentConnections))
            .add("total", static_cast<int64_t>(connStats.totalConnections))
            .add("active", static_cast<int64_t>(connStats.activeConnections))
            .add("bytes_received", static_cast<int64_t>(connStats.bytesReceived))
            .add("bytes_sent", static_cast<int64_t>(connStats.bytesSent));
        
        res.setJson(json.build());
    });
    
    // POST /api/test - 测试请求
    handler.post("/api/test", [](const HttpRequest& req, HttpResponse& res) {
        auto start = std::chrono::high_resolution_clock::now();
        
        // 模拟一些处理
        std::string message = "Test successful";
        if (!req.body.empty()) {
            message = "Received: " + req.body;
        }
        
        auto end = std::chrono::high_resolution_clock::now();
        double duration = std::chrono::duration<double, std::milli>(end - start).count();
        
        JsonBuilder json;
        json.add("success", true)
            .add("message", message)
            .add("processing_time_ms", duration);
        
        res.setJson(json.build());
    });
    
    // GET / - 欢迎页面
    handler.get("/", [](const HttpRequest&, HttpResponse& res) {
        std::string html = R"(
<!DOCTYPE html>
<html>
<head>
    <title>HCS - High Concurrency Server</title>
    <style>
        body { font-family: system-ui, sans-serif; max-width: 800px; margin: 50px auto; padding: 20px; }
        h1 { color: #0ea5e9; }
        .info { background: #f1f5f9; padding: 20px; border-radius: 8px; }
        a { color: #0ea5e9; }
    </style>
</head>
<body>
    <h1>High Concurrency Server</h1>
    <div class="info">
        <p><strong>Status:</strong> Running</p>
        <p><strong>Technology:</strong> C++17 + epoll + Thread Pool + Memory Pool</p>
        <p><strong>API Endpoints:</strong></p>
        <ul>
            <li><a href="/api/status">/api/status</a> - Server status</li>
            <li><a href="/api/stats">/api/stats</a> - Detailed statistics</li>
            <li><a href="/api/pool/thread">/api/pool/thread</a> - Thread pool status</li>
            <li><a href="/api/pool/memory">/api/pool/memory</a> - Memory pool status</li>
            <li><a href="/api/connections">/api/connections</a> - Connection info</li>
        </ul>
    </div>
</body>
</html>
)";
        res.setHtml(html);
    });
    
    LOG_INFO("Stats API routes registered");
}

} // namespace hcs
