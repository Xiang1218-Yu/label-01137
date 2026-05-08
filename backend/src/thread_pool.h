#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <future>
#include <atomic>
#include <memory>
#include "logger.h"

namespace hcs {

/**
 * 线程池统计信息
 */
struct ThreadPoolStats {
    size_t totalThreads;     // 总线程数
    size_t busyThreads;      // 忙碌线程数
    size_t idleThreads;      // 空闲线程数
    size_t queueSize;        // 任务队列长度
    size_t completedTasks;   // 已完成任务数
};

/**
 * 高性能线程池
 * 支持任务队列、动态线程管理
 */
class ThreadPool {
public:
    /**
     * 构造函数
     * @param numThreads 线程数量，默认为CPU核心数
     */
    explicit ThreadPool(size_t numThreads = 0);
    
    ~ThreadPool();
    
    // 禁止拷贝
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    
    /**
     * 提交任务到线程池
     * @param f 可调用对象
     * @param args 参数
     * @return std::future 用于获取结果
     */
    template<typename F, typename... Args>
    auto submit(F&& f, Args&&... args) 
        -> std::future<typename std::invoke_result<F, Args...>::type>;
    
    /**
     * 提交任务（无返回值版本）
     */
    void execute(std::function<void()> task);
    
    /**
     * 获取线程池统计信息
     */
    ThreadPoolStats getStats() const;
    
    /**
     * 获取线程数
     */
    size_t getThreadCount() const { return workers_.size(); }
    
    /**
     * 等待所有任务完成
     */
    void waitAll();
    
    /**
     * 停止线程池
     */
    void shutdown();
    
    /**
     * 是否已停止
     */
    bool isStopped() const { return stop_.load(std::memory_order_acquire); }

private:
    void workerThread(size_t id);
    
    std::vector<std::thread> workers_;           // 工作线程
    std::queue<std::function<void()>> tasks_;    // 任务队列
    
    mutable std::mutex queueMutex_;              // 队列锁
    std::condition_variable condition_;          // 条件变量
    std::condition_variable finishCondition_;    // 完成条件变量
    
    std::atomic<bool> stop_;                     // 停止标志
    std::atomic<size_t> busyCount_;              // 忙碌线程数
    std::atomic<size_t> completedTasks_;         // 已完成任务数
    std::atomic<size_t> pendingTasks_;           // 待处理任务数
};

// ==================== 模板实现 ====================

template<typename F, typename... Args>
auto ThreadPool::submit(F&& f, Args&&... args) 
    -> std::future<typename std::invoke_result<F, Args...>::type> {
    
    using ReturnType = typename std::invoke_result<F, Args...>::type;
    
    auto task = std::make_shared<std::packaged_task<ReturnType()>>(
        std::bind(std::forward<F>(f), std::forward<Args>(args)...)
    );
    
    std::future<ReturnType> result = task->get_future();
    
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        
        if (stop_.load(std::memory_order_acquire)) {
            throw std::runtime_error("ThreadPool is stopped, cannot submit task");
        }
        
        tasks_.emplace([task]() { (*task)(); });
        pendingTasks_.fetch_add(1, std::memory_order_relaxed);
    }
    
    condition_.notify_one();
    return result;
}

} // namespace hcs

#endif // THREAD_POOL_H
