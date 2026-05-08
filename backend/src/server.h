#ifndef SERVER_H
#define SERVER_H

#include <string>
#include <memory>
#include <atomic>
#include <thread>
#include "epoll_manager.h"
#include "thread_pool.h"
#include "memory_pool.h"
#include "http_handler.h"
#include "connection.h"
#include "stats_collector.h"
#include "logger.h"

namespace hcs {

/**
 * 服务器配置
 */
struct ServerConfig {
    std::string host = "0.0.0.0";
    uint16_t port = 8080;
    int backlog = 1024;
    size_t threadPoolSize = 0;       // 0 = auto (CPU cores)
    size_t maxConnections = 10000;
    double connectionTimeout = 60.0;  // 秒
    
    // 内存池配置
    size_t smallBufferCount = 1024;
    size_t mediumBufferCount = 512;
    size_t largeBufferCount = 128;
};

/**
 * 高并发 HTTP 服务器
 * 基于 epoll + 线程池 + 内存池
 */
class Server {
public:
    /**
     * 构造函数
     * @param config 服务器配置
     */
    explicit Server(const ServerConfig& config = ServerConfig());
    
    ~Server();
    
    // 禁止拷贝
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;
    
    /**
     * 初始化服务器
     * @return 是否成功
     */
    bool init();
    
    /**
     * 启动服务器
     */
    void start();
    
    /**
     * 停止服务器
     */
    void stop();
    
    /**
     * 是否正在运行
     */
    bool isRunning() const { return running_.load(std::memory_order_acquire); }
    
    /**
     * 获取 HTTP 处理器（用于注册路由）
     */
    HttpHandler& getHttpHandler() { return httpHandler_; }
    
    /**
     * 获取配置
     */
    const ServerConfig& getConfig() const { return config_; }

private:
    bool createListenSocket();
    void acceptConnection();
    void handleConnection(int fd, uint32_t events);
    void processRequest(ConnectionPtr conn);
    void cleanupTimerThread();
    
    ServerConfig config_;
    int listenFd_;
    
    std::unique_ptr<EpollManager> epoll_;
    std::unique_ptr<ThreadPool> threadPool_;
    std::unique_ptr<BufferPool> bufferPool_;
    
    HttpHandler httpHandler_;
    
    std::atomic<bool> running_;
    std::thread cleanupThread_;
};

} // namespace hcs

#endif // SERVER_H
