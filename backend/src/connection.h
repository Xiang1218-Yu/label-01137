#ifndef CONNECTION_H
#define CONNECTION_H

#include <string>
#include <memory>
#include <chrono>
#include <atomic>
#include <unordered_map>
#include <queue>
#include <mutex>
#include <vector>
#include "memory_pool.h"
#include "logger.h"

namespace hcs {

// 前向声明
class Connection;
class ConnectionPool;
using ConnectionPtr = std::shared_ptr<Connection>;

/**
 * 连接状态
 */
enum class ConnectionState {
    IDLE,           // 空闲（在池中）
    CONNECTING,     // 正在连接
    CONNECTED,      // 已连接
    READING,        // 正在读取
    WRITING,        // 正在写入
    CLOSING,        // 正在关闭
    CLOSED          // 已关闭
};

/**
 * 连接统计信息
 */
struct ConnectionStats {
    size_t currentConnections;   // 当前连接数
    size_t totalConnections;     // 总连接数
    size_t activeConnections;    // 活跃连接数
    size_t bytesReceived;        // 接收字节数
    size_t bytesSent;            // 发送字节数
    size_t pooledConnections;    // 池中空闲连接数
    size_t poolHits;             // 池命中次数
    size_t poolMisses;           // 池未命中次数
};

/**
 * TCP 连接封装
 * 支持池化复用
 */
class Connection : public std::enable_shared_from_this<Connection> {
public:
    /**
     * 构造函数
     * @param bufferPool 内存池引用（用于缓冲区）
     */
    explicit Connection(BufferPool* bufferPool = nullptr);
    
    ~Connection();
    
    // 禁止拷贝
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    
    /**
     * 初始化连接（用于池化复用）
     */
    void init(int fd, const std::string& clientAddr, uint16_t clientPort);
    
    /**
     * 重置连接（归还到池之前）
     */
    void reset();
    
    /**
     * 读取数据（使用内存池）
     * @return 读取的字节数，-1表示错误，0表示关闭
     */
    ssize_t read();
    
    /**
     * 发送数据
     * @param data 数据
     * @param len 长度
     * @return 发送的字节数，-1表示错误
     */
    ssize_t send(const char* data, size_t len);
    
    /**
     * 发送字符串
     */
    ssize_t send(const std::string& data);
    
    /**
     * 关闭连接
     */
    void close();
    
    /**
     * 获取文件描述符
     */
    int getFd() const { return fd_; }
    
    /**
     * 获取客户端地址
     */
    const std::string& getClientAddr() const { return clientAddr_; }
    
    /**
     * 获取客户端端口
     */
    uint16_t getClientPort() const { return clientPort_; }
    
    /**
     * 获取连接状态
     */
    ConnectionState getState() const { return state_.load(std::memory_order_acquire); }
    
    /**
     * 设置连接状态
     */
    void setState(ConnectionState state) { state_.store(state, std::memory_order_release); }
    
    /**
     * 获取读缓冲区
     */
    std::string& getReadBuffer() { return readBuffer_; }
    
    /**
     * 获取写缓冲区
     */
    std::string& getWriteBuffer() { return writeBuffer_; }
    
    /**
     * 清空读缓冲区
     */
    void clearReadBuffer() { readBuffer_.clear(); }
    
    /**
     * 清空写缓冲区
     */
    void clearWriteBuffer() { writeBuffer_.clear(); }
    
    /**
     * 追加到写缓冲区
     */
    void appendToWriteBuffer(const std::string& data) { writeBuffer_ += data; }
    
    /**
     * 是否有待发送数据
     */
    bool hasDataToSend() const { return !writeBuffer_.empty(); }
    
    /**
     * 刷新写缓冲区
     * @return 发送的字节数
     */
    ssize_t flush();
    
    /**
     * 获取创建时间
     */
    std::chrono::steady_clock::time_point getCreateTime() const { return createTime_; }
    
    /**
     * 获取最后活跃时间
     */
    std::chrono::steady_clock::time_point getLastActiveTime() const { return lastActiveTime_; }
    
    /**
     * 更新最后活跃时间
     */
    void updateLastActiveTime() { lastActiveTime_ = std::chrono::steady_clock::now(); }
    
    /**
     * 获取连接存活时间(秒)
     */
    double getAliveSeconds() const;
    
    /**
     * 是否超时
     * @param timeoutSeconds 超时时间(秒)
     */
    bool isTimeout(double timeoutSeconds) const;
    
    /**
     * 获取接收字节数
     */
    size_t getBytesReceived() const { return bytesReceived_; }
    
    /**
     * 获取发送字节数
     */
    size_t getBytesSent() const { return bytesSent_; }

private:
    int fd_;                                              // socket fd
    std::string clientAddr_;                              // 客户端地址
    uint16_t clientPort_;                                 // 客户端端口
    std::atomic<ConnectionState> state_;                  // 连接状态
    
    std::string readBuffer_;                              // 读缓冲区
    std::string writeBuffer_;                             // 写缓冲区
    
    // 内存池缓冲区
    BufferPool* bufferPool_;                              // 内存池引用
    char* poolBuffer_;                                    // 从池中分配的缓冲区
    size_t poolBufferSize_;                               // 缓冲区大小
    
    std::chrono::steady_clock::time_point createTime_;    // 创建时间
    std::chrono::steady_clock::time_point lastActiveTime_;// 最后活跃时间
    
    // 统计
    size_t bytesReceived_;                                // 本连接接收字节
    size_t bytesSent_;                                    // 本连接发送字节
    
    static constexpr size_t BUFFER_SIZE = 4096;           // 单次读取大小
};

/**
 * 连接对象池
 * 预创建连接对象，避免频繁分配/释放
 */
class ConnectionPool {
public:
    /**
     * 构造函数
     * @param poolSize 池大小
     * @param bufferPool 内存池引用
     */
    ConnectionPool(size_t poolSize, BufferPool* bufferPool);
    
    ~ConnectionPool() = default;
    
    /**
     * 从池中获取连接
     * @return 连接对象，如果池为空则创建新的
     */
    ConnectionPtr acquire();
    
    /**
     * 归还连接到池
     * @param conn 连接对象
     */
    void release(ConnectionPtr conn);
    
    /**
     * 获取池中空闲连接数
     */
    size_t getPooledCount() const;
    
    /**
     * 获取命中统计
     */
    size_t getHits() const { return hits_.load(std::memory_order_relaxed); }
    size_t getMisses() const { return misses_.load(std::memory_order_relaxed); }

private:
    std::queue<ConnectionPtr> pool_;
    mutable std::mutex mutex_;
    BufferPool* bufferPool_;
    size_t maxSize_;
    std::atomic<size_t> hits_{0};
    std::atomic<size_t> misses_{0};
};

class EpollManager;

/**
 * 连接管理器
 * 管理所有活跃连接，集成连接池
 */
class ConnectionManager {
public:
    static ConnectionManager& getInstance();
    
    // 禁止拷贝
    ConnectionManager(const ConnectionManager&) = delete;
    ConnectionManager& operator=(const ConnectionManager&) = delete;
    
    /**
     * 初始化连接池
     */
    void init(size_t poolSize, BufferPool* bufferPool);
    
    /**
     * 设置 EpollManager（用于自动清理 epoll 事件）
     */
    void setEpollManager(EpollManager* epollManager);
    
    /**
     * 创建新连接（从池获取）
     */
    ConnectionPtr createConnection(int fd, const std::string& addr, uint16_t port);
    
    /**
     * 获取连接
     */
    ConnectionPtr getConnection(int fd);
    
    /**
     * 移除连接（归还到池）
     */
    void removeConnection(int fd);
    
    /**
     * 更新字节统计
     */
    void addBytesReceived(size_t bytes);
    void addBytesSent(size_t bytes);
    
    /**
     * 获取统计信息
     */
    ConnectionStats getStats() const;
    
    /**
     * 清理超时连接
     * @param timeoutSeconds 超时时间
     * @return 清理的连接数
     */
    size_t cleanupTimeoutConnections(double timeoutSeconds);
    
    /**
     * 关闭所有连接
     */
    void closeAll();

private:
    ConnectionManager() = default;
    ~ConnectionManager() = default;
    
    std::unordered_map<int, ConnectionPtr> connections_;
    mutable std::mutex mutex_;
    
    std::unique_ptr<ConnectionPool> pool_;
    EpollManager* epollManager_{nullptr};
    
    std::atomic<size_t> totalConnections_{0};
    std::atomic<size_t> bytesReceived_{0};
    std::atomic<size_t> bytesSent_{0};
};

} // namespace hcs

#endif // CONNECTION_H
