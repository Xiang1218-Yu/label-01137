#include "server.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <chrono>

namespace hcs {

Server::Server(const ServerConfig& config)
    : config_(config)
    , listenFd_(-1)
    , running_(false) {
}

Server::~Server() {
    stop();
    
    if (listenFd_ >= 0) {
        close(listenFd_);
    }
}

bool Server::init() {
    LOG_INFO("Initializing server...");
    
    // 创建 epoll
    epoll_ = std::make_unique<EpollManager>(static_cast<int>(config_.maxConnections));
    if (!epoll_->init()) {
        LOG_ERROR("Failed to initialize epoll");
        return false;
    }
    
    // 创建线程池
    threadPool_ = std::make_unique<ThreadPool>(config_.threadPoolSize);
    
    // 创建内存池
    bufferPool_ = std::make_unique<BufferPool>(
        config_.smallBufferCount,
        config_.mediumBufferCount,
        config_.largeBufferCount
    );
    
    // 初始化连接池（使用内存池）
    ConnectionManager::getInstance().init(
        config_.maxConnections / 10,  // 预创建10%的连接对象
        bufferPool_.get()
    );
    
    // 创建监听 socket
    if (!createListenSocket()) {
        return false;
    }
    
    // 初始化统计收集器
    StatsCollector::getInstance().init();
    StatsCollector::getInstance().setThreadPool(threadPool_.get());
    StatsCollector::getInstance().setBufferPool(bufferPool_.get());
    
    // 注册统计 API 路由
    registerStatsRoutes(httpHandler_);
    
    LOG_INFO("Server initialized successfully");
    return true;
}

bool Server::createListenSocket() {
    // 创建 socket
    listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) {
        LOG_ERROR("Failed to create socket: " + std::string(strerror(errno)));
        return false;
    }
    
    // 设置 socket 选项
    setReuseAddr(listenFd_);
    setReusePort(listenFd_);
    setNonBlocking(listenFd_);
    
    // 绑定地址
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config_.port);
    
    if (inet_pton(AF_INET, config_.host.c_str(), &addr.sin_addr) <= 0) {
        LOG_ERROR("Invalid address: " + config_.host);
        return false;
    }
    
    if (bind(listenFd_, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
        LOG_ERROR("Failed to bind: " + std::string(strerror(errno)));
        return false;
    }
    
    // 开始监听
    if (listen(listenFd_, config_.backlog) < 0) {
        LOG_ERROR("Failed to listen: " + std::string(strerror(errno)));
        return false;
    }
    
    // 添加到 epoll
    epoll_->add(listenFd_, EPOLLIN, [this](int fd, uint32_t events) {
        (void)fd;
        (void)events;
        acceptConnection();
    }, false);  // 监听 socket 使用 LT 模式
    
    LOG_INFO("Server listening on " + config_.host + ":" + std::to_string(config_.port));
    return true;
}

void Server::acceptConnection() {
    while (true) {
        struct sockaddr_in clientAddr;
        socklen_t addrLen = sizeof(clientAddr);
        
        int clientFd = accept4(listenFd_, 
                               reinterpret_cast<struct sockaddr*>(&clientAddr),
                               &addrLen, 
                               SOCK_NONBLOCK | SOCK_CLOEXEC);
        
        if (clientFd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;  // 没有更多连接
            }
            if (errno == EINTR) {
                continue;
            }
            LOG_ERROR("Accept error: " + std::string(strerror(errno)));
            break;
        }
        
        // 检查连接数限制
        auto stats = ConnectionManager::getInstance().getStats();
        if (stats.currentConnections >= config_.maxConnections) {
            LOG_WARN("Connection limit reached, rejecting connection");
            close(clientFd);
            continue;
        }
        
        // 设置 socket 选项
        setTcpNoDelay(clientFd);
        setKeepAlive(clientFd);
        
        // 获取客户端信息
        char clientIP[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, INET_ADDRSTRLEN);
        uint16_t clientPort = ntohs(clientAddr.sin_port);
        
        // 创建连接对象
        auto conn = ConnectionManager::getInstance().createConnection(
            clientFd, clientIP, clientPort);
        
        // 添加到 epoll (ET 模式)
        epoll_->add(clientFd, EPOLLIN | EPOLLOUT | EPOLLRDHUP,
            [this](int fd, uint32_t events) {
                handleConnection(fd, events);
            }, true);
        
        LOG_DEBUG("Accepted connection from " + std::string(clientIP) + 
                  ":" + std::to_string(clientPort) + ", fd=" + std::to_string(clientFd));
    }
}

void Server::handleConnection(int fd, uint32_t events) {
    auto conn = ConnectionManager::getInstance().getConnection(fd);
    if (!conn) {
        LOG_WARN("Connection not found for fd=" + std::to_string(fd));
        epoll_->remove(fd);
        return;
    }
    
    // 检查错误事件
    if (events & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) {
        LOG_DEBUG("Connection error/hangup, fd=" + std::to_string(fd));
        epoll_->remove(fd);
        ConnectionManager::getInstance().removeConnection(fd);
        return;
    }
    
    // 处理可读事件
    if (events & EPOLLIN) {
        ssize_t n = conn->read();
        
        if (n < 0) {
            epoll_->remove(fd);
            ConnectionManager::getInstance().removeConnection(fd);
            return;
        }
        
        if (n == 0) {
            // 对端关闭
            epoll_->remove(fd);
            ConnectionManager::getInstance().removeConnection(fd);
            return;
        }
        
        // 提交到线程池处理
        auto connPtr = conn;  // 延长生命周期
        threadPool_->execute([this, connPtr]() {
            processRequest(connPtr);
        });
    }
    
    // 处理可写事件
    if (events & EPOLLOUT) {
        if (conn->hasDataToSend()) {
            ssize_t n = conn->flush();
            if (n < 0) {
                epoll_->remove(fd);
                ConnectionManager::getInstance().removeConnection(fd);
            }
        }
    }
}

void Server::processRequest(ConnectionPtr conn) {
    auto startTime = std::chrono::high_resolution_clock::now();
    
    StatsCollector::getInstance().recordRequestStart();
    
    bool success = true;
    try {
        // 处理 HTTP 请求
        std::string response = httpHandler_.process(conn);
        
        // 发送响应
        ssize_t sent = conn->send(response);
        if (sent < 0) {
            success = false;
        }
        
        // 清空读缓冲区
        conn->clearReadBuffer();
        
    } catch (const std::exception& e) {
        LOG_ERROR("Request processing error: " + std::string(e.what()));
        success = false;
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    double responseTimeMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
    
    StatsCollector::getInstance().recordRequestEnd(success, responseTimeMs);
}

void Server::cleanupTimerThread() {
    while (running_.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        
        if (!running_.load(std::memory_order_acquire)) {
            break;
        }
        
        // 清理超时连接
        ConnectionManager::getInstance().cleanupTimeoutConnections(config_.connectionTimeout);
    }
}

void Server::start() {
    running_.store(true, std::memory_order_release);
    
    // 启动清理线程
    cleanupThread_ = std::thread(&Server::cleanupTimerThread, this);
    
    LOG_INFO("========================================");
    LOG_INFO("  Startup Success!");
    LOG_INFO("  Server running on http://" + config_.host + ":" + std::to_string(config_.port));
    LOG_INFO("  API: http://localhost:" + std::to_string(config_.port) + "/api/status");
    LOG_INFO("========================================");
    
    // 主事件循环
    while (running_.load(std::memory_order_acquire)) {
        int n = epoll_->wait(1000);  // 1秒超时
        
        if (n > 0) {
            epoll_->dispatch();
        }
    }
    
    LOG_INFO("Server stopped");
}

void Server::stop() {
    if (!running_.load(std::memory_order_acquire)) {
        return;
    }
    
    LOG_INFO("Stopping server...");
    
    running_.store(false, std::memory_order_release);
    epoll_->stop();
    
    // 等待清理线程
    if (cleanupThread_.joinable()) {
        cleanupThread_.join();
    }
    
    // 关闭所有连接
    ConnectionManager::getInstance().closeAll();
    
    // 停止线程池
    if (threadPool_) {
        threadPool_->shutdown();
    }
    
    LOG_INFO("Server stopped successfully");
}

} // namespace hcs
