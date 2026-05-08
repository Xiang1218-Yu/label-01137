#include "connection.h"
#include <unistd.h>
#include <sys/socket.h>
#include <cerrno>
#include <cstring>
#include <memory>

namespace hcs {

// ==================== Connection ====================

Connection::Connection(BufferPool* bufferPool)
    : fd_(-1)
    , clientPort_(0)
    , state_(ConnectionState::IDLE)
    , bufferPool_(bufferPool)
    , poolBuffer_(nullptr)
    , poolBufferSize_(0)
    , bytesReceived_(0)
    , bytesSent_(0) {
    
    readBuffer_.reserve(BUFFER_SIZE);
    writeBuffer_.reserve(BUFFER_SIZE);
    
    // 从内存池分配读缓冲区
    if (bufferPool_) {
        auto [buf, size] = bufferPool_->allocate(BUFFER_SIZE);
        poolBuffer_ = static_cast<char*>(buf);
        poolBufferSize_ = size;
        LOG_DEBUG("Connection: allocated buffer from pool, size=" + std::to_string(size));
    }
}

Connection::~Connection() {
    close();
    
    // 归还内存池缓冲区
    if (bufferPool_ && poolBuffer_) {
        bufferPool_->deallocate(poolBuffer_, poolBufferSize_);
        poolBuffer_ = nullptr;
        LOG_DEBUG("Connection: returned buffer to pool");
    }
}

void Connection::init(int fd, const std::string& clientAddr, uint16_t clientPort) {
    fd_ = fd;
    clientAddr_ = clientAddr;
    clientPort_ = clientPort;
    state_.store(ConnectionState::CONNECTED, std::memory_order_release);
    createTime_ = std::chrono::steady_clock::now();
    lastActiveTime_ = createTime_;
    bytesReceived_ = 0;
    bytesSent_ = 0;
    
    LOG_DEBUG("Connection initialized: fd=" + std::to_string(fd) + 
              ", client=" + clientAddr + ":" + std::to_string(clientPort));
}

void Connection::reset() {
    // 关闭旧连接
    if (fd_ >= 0) {
        ::close(fd_);
    }
    
    fd_ = -1;
    clientAddr_.clear();
    clientPort_ = 0;
    state_.store(ConnectionState::IDLE, std::memory_order_release);
    readBuffer_.clear();
    writeBuffer_.clear();
    bytesReceived_ = 0;
    bytesSent_ = 0;
    
    LOG_DEBUG("Connection reset for pool reuse");
}

ssize_t Connection::read() {
    ssize_t totalRead = 0;
    
    std::unique_ptr<char[]> tempBuffer;
    char* buffer = poolBuffer_;
    size_t bufSize = poolBufferSize_;
    
    if (!poolBuffer_) {
        tempBuffer = std::make_unique<char[]>(BUFFER_SIZE);
        buffer = tempBuffer.get();
        bufSize = BUFFER_SIZE;
    }
    
    while (true) {
        ssize_t n = ::recv(fd_, buffer, bufSize, 0);
        
        if (n > 0) {
            try {
                readBuffer_.append(buffer, n);
            } catch (...) {
                LOG_ERROR("Failed to append to read buffer, possible out of memory");
                return -1;
            }
            totalRead += n;
            bytesReceived_ += n;
            updateLastActiveTime();
            
            ConnectionManager::getInstance().addBytesReceived(n);
        } else if (n == 0) {
            LOG_DEBUG("Connection closed by peer: fd=" + std::to_string(fd_));
            state_.store(ConnectionState::CLOSING, std::memory_order_release);
            return 0;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            } else if (errno == EINTR) {
                continue;
            } else {
                LOG_ERROR("Read error on fd=" + std::to_string(fd_) + 
                          ": " + std::string(strerror(errno)));
                return -1;
            }
        }
    }
    
    if (totalRead > 0) {
        LOG_DEBUG("Connection read: fd=" + std::to_string(fd_) + 
                  ", bytes=" + std::to_string(totalRead) +
                  ", total_received=" + std::to_string(bytesReceived_));
    }
    
    return totalRead;
}

ssize_t Connection::send(const char* data, size_t len) {
    ssize_t totalSent = 0;
    
    while (len > 0) {
        ssize_t n = ::send(fd_, data, len, MSG_NOSIGNAL);
        
        if (n > 0) {
            data += n;
            len -= n;
            totalSent += n;
            bytesSent_ += n;
            updateLastActiveTime();
            
            // 更新全局统计
            ConnectionManager::getInstance().addBytesSent(n);
        } else if (n == 0) {
            break;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // 发送缓冲区满，保存剩余数据
                writeBuffer_.append(data, len);
                break;
            } else if (errno == EINTR) {
                continue;
            } else {
                LOG_ERROR("Send error on fd=" + std::to_string(fd_) + 
                          ": " + std::string(strerror(errno)));
                return -1;
            }
        }
    }
    
    if (totalSent > 0) {
        LOG_DEBUG("Connection send: fd=" + std::to_string(fd_) + 
                  ", bytes=" + std::to_string(totalSent) +
                  ", total_sent=" + std::to_string(bytesSent_));
    }
    
    return totalSent;
}

ssize_t Connection::send(const std::string& data) {
    return send(data.c_str(), data.size());
}

ssize_t Connection::flush() {
    if (writeBuffer_.empty()) {
        return 0;
    }
    
    ssize_t sent = send(writeBuffer_.c_str(), writeBuffer_.size());
    
    if (sent > 0) {
        writeBuffer_.erase(0, sent);
    }
    
    return sent;
}

void Connection::close() {
    ConnectionState expected = ConnectionState::CONNECTED;
    if (!state_.compare_exchange_strong(expected, ConnectionState::CLOSING)) {
        expected = ConnectionState::READING;
        if (!state_.compare_exchange_strong(expected, ConnectionState::CLOSING)) {
            expected = ConnectionState::WRITING;
            state_.compare_exchange_strong(expected, ConnectionState::CLOSING);
        }
    }
    
    if (fd_ >= 0) {
        ::close(fd_);
        LOG_DEBUG("Connection closed: fd=" + std::to_string(fd_) +
                  ", received=" + std::to_string(bytesReceived_) +
                  ", sent=" + std::to_string(bytesSent_));
        fd_ = -1;
        state_.store(ConnectionState::CLOSED, std::memory_order_release);
    }
}

double Connection::getAliveSeconds() const {
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(now - createTime_);
    return duration.count() / 1000.0;
}

bool Connection::isTimeout(double timeoutSeconds) const {
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastActiveTime_);
    return duration.count() / 1000.0 > timeoutSeconds;
}

// ==================== ConnectionPool ====================

ConnectionPool::ConnectionPool(size_t poolSize, BufferPool* bufferPool)
    : bufferPool_(bufferPool)
    , maxSize_(poolSize) {
    
    // 预创建连接对象
    for (size_t i = 0; i < poolSize; ++i) {
        auto conn = std::make_shared<Connection>(bufferPool);
        pool_.push(conn);
    }
    
    LOG_INFO("ConnectionPool created: size=" + std::to_string(poolSize));
}

ConnectionPtr ConnectionPool::acquire() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!pool_.empty()) {
        auto conn = pool_.front();
        pool_.pop();
        hits_.fetch_add(1, std::memory_order_relaxed);
        LOG_DEBUG("ConnectionPool: acquired from pool, remaining=" + std::to_string(pool_.size()));
        return conn;
    }
    
    // 池空，创建新连接
    misses_.fetch_add(1, std::memory_order_relaxed);
    LOG_DEBUG("ConnectionPool: pool empty, creating new connection");
    return std::make_shared<Connection>(bufferPool_);
}

void ConnectionPool::release(ConnectionPtr conn) {
    if (!conn) return;
    
    conn->reset();
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (pool_.size() < maxSize_) {
        pool_.push(conn);
        LOG_DEBUG("ConnectionPool: returned to pool, size=" + std::to_string(pool_.size()));
    } else {
        LOG_DEBUG("ConnectionPool: pool full, connection will be destroyed");
    }
}

size_t ConnectionPool::getPooledCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pool_.size();
}

// ==================== ConnectionManager ====================

ConnectionManager& ConnectionManager::getInstance() {
    static ConnectionManager instance;
    return instance;
}

void ConnectionManager::init(size_t poolSize, BufferPool* bufferPool) {
    pool_ = std::make_unique<ConnectionPool>(poolSize, bufferPool);
    LOG_INFO("ConnectionManager initialized with pool size=" + std::to_string(poolSize));
}

void ConnectionManager::setEpollRemoveCallback(std::function<void(int)> callback) {
    epollRemoveCallback_ = std::move(callback);
}

ConnectionPtr ConnectionManager::createConnection(int fd, const std::string& addr, uint16_t port) {
    ConnectionPtr conn;
    
    if (pool_) {
        conn = pool_->acquire();
    } else {
        conn = std::make_shared<Connection>(nullptr);
    }
    
    conn->init(fd, addr, port);
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        connections_[fd] = conn;
    }
    
    totalConnections_.fetch_add(1, std::memory_order_relaxed);
    
    LOG_DEBUG("ConnectionManager: created connection, fd=" + std::to_string(fd) +
              ", total=" + std::to_string(totalConnections_.load()));
    
    return conn;
}

ConnectionPtr ConnectionManager::getConnection(int fd) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        return it->second;
    }
    return nullptr;
}

void ConnectionManager::removeConnection(int fd) {
    ConnectionPtr conn;
    
    if (epollRemoveCallback_) {
        epollRemoveCallback_(fd);
    }
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = connections_.find(fd);
        if (it != connections_.end()) {
            conn = it->second;
            connections_.erase(it);
        }
    }
    
    if (conn) {
        conn->close();
        
        if (pool_) {
            pool_->release(conn);
        }
        
        LOG_DEBUG("ConnectionManager: removed connection, fd=" + std::to_string(fd));
    }
}

void ConnectionManager::addBytesReceived(size_t bytes) {
    bytesReceived_.fetch_add(bytes, std::memory_order_relaxed);
}

void ConnectionManager::addBytesSent(size_t bytes) {
    bytesSent_.fetch_add(bytes, std::memory_order_relaxed);
}

ConnectionStats ConnectionManager::getStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    ConnectionStats stats;
    stats.currentConnections = connections_.size();
    stats.totalConnections = totalConnections_.load(std::memory_order_relaxed);
    stats.bytesReceived = bytesReceived_.load(std::memory_order_relaxed);
    stats.bytesSent = bytesSent_.load(std::memory_order_relaxed);
    
    // 池统计
    if (pool_) {
        stats.pooledConnections = pool_->getPooledCount();
        stats.poolHits = pool_->getHits();
        stats.poolMisses = pool_->getMisses();
    } else {
        stats.pooledConnections = 0;
        stats.poolHits = 0;
        stats.poolMisses = 0;
    }
    
    // 计算活跃连接数（最近30秒有活动）
    stats.activeConnections = 0;
    for (const auto& pair : connections_) {
        if (!pair.second->isTimeout(30.0)) {
            stats.activeConnections++;
        }
    }
    
    return stats;
}

size_t ConnectionManager::cleanupTimeoutConnections(double timeoutSeconds) {
    std::vector<int> toRemove;
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& pair : connections_) {
            if (pair.second->isTimeout(timeoutSeconds)) {
                toRemove.push_back(pair.first);
            }
        }
    }
    
    for (int fd : toRemove) {
        removeConnection(fd);
    }
    
    if (!toRemove.empty()) {
        LOG_INFO("Cleaned up " + std::to_string(toRemove.size()) + " timeout connections");
    }
    
    return toRemove.size();
}

void ConnectionManager::closeAll() {
    std::vector<int> fds;
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& pair : connections_) {
            fds.push_back(pair.first);
        }
    }
    
    if (epollRemoveCallback_) {
        for (int fd : fds) {
            epollRemoveCallback_(fd);
        }
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& pair : connections_) {
        pair.second->close();
        if (pool_) {
            pool_->release(pair.second);
        }
    }
    connections_.clear();
    
    LOG_INFO("ConnectionManager: closed all connections");
}

} // namespace hcs
