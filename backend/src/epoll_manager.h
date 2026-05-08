#ifndef EPOLL_MANAGER_H
#define EPOLL_MANAGER_H

#include <sys/epoll.h>
#include <functional>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <vector>
#include "logger.h"

namespace hcs {

/**
 * 事件类型
 */
enum class EventType {
    READ = EPOLLIN,
    WRITE = EPOLLOUT,
    ERROR = EPOLLERR,
    HANGUP = EPOLLHUP,
    RDHUP = EPOLLRDHUP  // 对端关闭连接
};

/**
 * 事件回调函数类型
 * @param fd 文件描述符
 * @param events 事件掩码
 */
using EventCallback = std::function<void(int fd, uint32_t events)>;

/**
 * Epoll 事件管理器
 * 封装 epoll 操作，支持边缘触发(ET)模式
 */
class EpollManager {
public:
    /**
     * 构造函数
     * @param maxEvents 最大事件数
     */
    explicit EpollManager(int maxEvents = 10000);
    
    ~EpollManager();
    
    // 禁止拷贝
    EpollManager(const EpollManager&) = delete;
    EpollManager& operator=(const EpollManager&) = delete;
    
    /**
     * 初始化 epoll
     * @return 是否成功
     */
    bool init();
    
    /**
     * 添加文件描述符
     * @param fd 文件描述符
     * @param events 监听的事件
     * @param callback 事件回调
     * @param useET 是否使用边缘触发模式
     * @return 是否成功
     */
    bool add(int fd, uint32_t events, EventCallback callback, bool useET = true);
    
    /**
     * 修改文件描述符的监听事件
     * @param fd 文件描述符
     * @param events 新的事件
     * @return 是否成功
     */
    bool modify(int fd, uint32_t events);
    
    /**
     * 删除文件描述符
     * @param fd 文件描述符
     * @return 是否成功
     */
    bool remove(int fd);
    
    /**
     * 等待事件
     * @param timeout 超时时间(毫秒)，-1表示永久等待
     * @return 就绪事件数量，-1表示错误
     */
    int wait(int timeout = -1);
    
    /**
     * 处理所有就绪事件
     */
    void dispatch();
    
    /**
     * 获取 epoll 文件描述符
     */
    int getEpollFd() const { return epollFd_; }
    
    /**
     * 获取监听的fd数量
     */
    size_t getFdCount() const;
    
    /**
     * 停止事件循环
     */
    void stop() { running_.store(false, std::memory_order_release); }
    
    /**
     * 是否正在运行
     */
    bool isRunning() const { return running_.load(std::memory_order_acquire); }

private:
    int epollFd_;                                          // epoll 文件描述符
    int maxEvents_;                                        // 最大事件数
    std::vector<struct epoll_event> events_;              // 事件数组
    std::unordered_map<int, EventCallback> callbacks_;    // fd -> 回调映射
    mutable std::mutex mutex_;                            // 保护 callbacks_
    std::atomic<bool> running_;                           // 运行状态
    int readyCount_;                                      // 就绪事件数
};

/**
 * 设置文件描述符为非阻塞模式
 * @param fd 文件描述符
 * @return 是否成功
 */
bool setNonBlocking(int fd);

/**
 * 设置 socket 选项
 */
bool setReuseAddr(int fd);
bool setReusePort(int fd);
bool setTcpNoDelay(int fd);
bool setKeepAlive(int fd);

} // namespace hcs

#endif // EPOLL_MANAGER_H
