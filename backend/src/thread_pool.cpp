#include "thread_pool.h"
#include <sstream>

namespace hcs {

ThreadPool::ThreadPool(size_t numThreads)
    : stop_(false)
    , busyCount_(0)
    , completedTasks_(0)
    , pendingTasks_(0) {
    
    // 默认使用CPU核心数
    if (numThreads == 0) {
        numThreads = std::thread::hardware_concurrency();
        if (numThreads == 0) {
            numThreads = 4; // 回退默认值
        }
    }
    
    workers_.reserve(numThreads);
    
    for (size_t i = 0; i < numThreads; ++i) {
        workers_.emplace_back(&ThreadPool::workerThread, this, i);
    }
    
    LOG_INFO("ThreadPool created with " + std::to_string(numThreads) + " threads");
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::workerThread(size_t id) {
    std::stringstream ss;
    ss << "Worker thread " << id << " started";
    LOG_DEBUG(ss.str());
    
    while (true) {
        std::function<void()> task;
        
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            
            condition_.wait(lock, [this] {
                return stop_.load(std::memory_order_acquire) || !tasks_.empty();
            });
            
            if (stop_.load(std::memory_order_acquire) && tasks_.empty()) {
                break;
            }
            
            if (!tasks_.empty()) {
                task = std::move(tasks_.front());
                tasks_.pop();
            }
        }
        
        if (task) {
            busyCount_.fetch_add(1, std::memory_order_relaxed);
            
            try {
                task();
            } catch (const std::exception& e) {
                LOG_ERROR("Task exception: " + std::string(e.what()));
            } catch (...) {
                LOG_ERROR("Task unknown exception");
            }
            
            busyCount_.fetch_sub(1, std::memory_order_relaxed);
            completedTasks_.fetch_add(1, std::memory_order_relaxed);
            pendingTasks_.fetch_sub(1, std::memory_order_relaxed);
            
            // 通知等待者
            finishCondition_.notify_all();
        }
    }
    
    ss.str("");
    ss << "Worker thread " << id << " exited";
    LOG_DEBUG(ss.str());
}

void ThreadPool::execute(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        
        if (stop_.load(std::memory_order_acquire)) {
            LOG_WARN("ThreadPool is stopped, task rejected");
            return;
        }
        
        tasks_.emplace(std::move(task));
        pendingTasks_.fetch_add(1, std::memory_order_relaxed);
    }
    
    condition_.notify_one();
}

ThreadPoolStats ThreadPool::getStats() const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    
    ThreadPoolStats stats;
    stats.totalThreads = workers_.size();
    stats.busyThreads = busyCount_.load(std::memory_order_relaxed);
    stats.idleThreads = stats.totalThreads - stats.busyThreads;
    stats.queueSize = tasks_.size();
    stats.completedTasks = completedTasks_.load(std::memory_order_relaxed);
    
    return stats;
}

void ThreadPool::waitAll() {
    std::unique_lock<std::mutex> lock(queueMutex_);
    
    finishCondition_.wait(lock, [this] {
        return tasks_.empty() && busyCount_.load(std::memory_order_relaxed) == 0;
    });
}

void ThreadPool::shutdown() {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (stop_.load(std::memory_order_acquire)) {
            return; // 已经停止
        }
        stop_.store(true, std::memory_order_release);
    }
    
    condition_.notify_all();
    
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    
    LOG_INFO("ThreadPool shutdown complete, completed tasks: " + 
             std::to_string(completedTasks_.load()));
}

} // namespace hcs
