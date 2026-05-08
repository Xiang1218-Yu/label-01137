#include "epoll_manager.h"
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <cstring>

namespace hcs {

EpollManager::EpollManager(int maxEvents)
    : epollFd_(-1)
    , maxEvents_(maxEvents)
    , running_(false)
    , readyCount_(0) {
    events_.resize(maxEvents);
}

EpollManager::~EpollManager() {
    if (epollFd_ >= 0) {
        close(epollFd_);
        LOG_INFO("EpollManager destroyed");
    }
}

bool EpollManager::init() {
    epollFd_ = epoll_create1(EPOLL_CLOEXEC);
    
    if (epollFd_ < 0) {
        LOG_ERROR("Failed to create epoll: " + std::string(strerror(errno)));
        return false;
    }
    
    running_.store(true, std::memory_order_release);
    LOG_INFO("EpollManager initialized, epoll_fd=" + std::to_string(epollFd_));
    return true;
}

bool EpollManager::add(int fd, uint32_t events, EventCallback callback, bool useET) {
    struct epoll_event ev;
    ev.events = events;
    
    if (useET) {
        ev.events |= EPOLLET;  // 边缘触发
    }
    
    ev.events |= EPOLLRDHUP;   // 检测对端关闭
    ev.data.fd = fd;
    
    if (epoll_ctl(epollFd_, EPOLL_CTL_ADD, fd, &ev) < 0) {
        LOG_ERROR("Failed to add fd " + std::to_string(fd) + 
                  " to epoll: " + std::string(strerror(errno)));
        return false;
    }
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callbacks_[fd] = std::move(callback);
    }
    
    LOG_DEBUG("Added fd " + std::to_string(fd) + " to epoll, events=" + 
              std::to_string(events) + ", ET=" + (useET ? "true" : "false"));
    return true;
}

bool EpollManager::modify(int fd, uint32_t events) {
    struct epoll_event ev;
    ev.events = events | EPOLLET | EPOLLRDHUP;
    ev.data.fd = fd;
    
    if (epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &ev) < 0) {
        LOG_ERROR("Failed to modify fd " + std::to_string(fd) + 
                  " in epoll: " + std::string(strerror(errno)));
        return false;
    }
    
    return true;
}

bool EpollManager::remove(int fd) {
    if (epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr) < 0) {
        // ENOENT 表示 fd 不在 epoll 中，不算错误
        if (errno != ENOENT) {
            LOG_ERROR("Failed to remove fd " + std::to_string(fd) + 
                      " from epoll: " + std::string(strerror(errno)));
            return false;
        }
    }
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callbacks_.erase(fd);
    }
    
    LOG_DEBUG("Removed fd " + std::to_string(fd) + " from epoll");
    return true;
}

int EpollManager::wait(int timeout) {
    readyCount_ = epoll_wait(epollFd_, events_.data(), maxEvents_, timeout);
    
    if (readyCount_ < 0) {
        if (errno == EINTR) {
            // 被信号中断，不算错误
            return 0;
        }
        LOG_ERROR("epoll_wait error: " + std::string(strerror(errno)));
    }
    
    return readyCount_;
}

void EpollManager::dispatch() {
    for (int i = 0; i < readyCount_; ++i) {
        int fd = events_[i].data.fd;
        uint32_t events = events_[i].events;
        
        EventCallback callback;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = callbacks_.find(fd);
            if (it != callbacks_.end()) {
                callback = it->second;
            }
        }
        
        if (callback) {
            callback(fd, events);
        } else {
            LOG_WARN("No callback for fd " + std::to_string(fd));
        }
    }
}

size_t EpollManager::getFdCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return callbacks_.size();
}

// ==================== 辅助函数 ====================

bool setNonBlocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        LOG_ERROR("fcntl F_GETFL error: " + std::string(strerror(errno)));
        return false;
    }
    
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        LOG_ERROR("fcntl F_SETFL error: " + std::string(strerror(errno)));
        return false;
    }
    
    return true;
}

bool setReuseAddr(int fd) {
    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        LOG_ERROR("setsockopt SO_REUSEADDR error: " + std::string(strerror(errno)));
        return false;
    }
    return true;
}

bool setReusePort(int fd) {
    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) < 0) {
        LOG_ERROR("setsockopt SO_REUSEPORT error: " + std::string(strerror(errno)));
        return false;
    }
    return true;
}

bool setTcpNoDelay(int fd) {
    int opt = 1;
    if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt)) < 0) {
        LOG_ERROR("setsockopt TCP_NODELAY error: " + std::string(strerror(errno)));
        return false;
    }
    return true;
}

bool setKeepAlive(int fd) {
    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &opt, sizeof(opt)) < 0) {
        LOG_ERROR("setsockopt SO_KEEPALIVE error: " + std::string(strerror(errno)));
        return false;
    }
    return true;
}

} // namespace hcs
