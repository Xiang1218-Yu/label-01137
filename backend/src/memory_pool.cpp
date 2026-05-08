#include "memory_pool.h"
#include <cstring>
#include <algorithm>

namespace hcs {

// ==================== MemoryPool ====================

MemoryPool::MemoryPool(size_t blockSize, size_t blockCount)
    : blockSize_(blockSize)
    , blockCount_(blockCount)
    , memory_(nullptr)
    , allocatedCount_(0) {
    
    // 确保块大小至少能存储一个指针
    if (blockSize_ < sizeof(void*)) {
        blockSize_ = sizeof(void*);
    }
    
    // 分配整块内存
    memory_ = new char[blockSize_ * blockCount_];
    
    // 初始化空闲列表
    freeList_.reserve(blockCount_);
    for (size_t i = 0; i < blockCount_; ++i) {
        freeList_.push_back(memory_ + i * blockSize_);
    }
    
    LOG_INFO("MemoryPool created: blockSize=" + std::to_string(blockSize_) + 
             ", blockCount=" + std::to_string(blockCount_) +
             ", totalMemory=" + std::to_string(blockSize_ * blockCount_ / 1024) + "KB");
}

MemoryPool::~MemoryPool() {
    delete[] memory_;
    LOG_INFO("MemoryPool destroyed");
}

void* MemoryPool::allocate() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (freeList_.empty()) {
        LOG_WARN("MemoryPool exhausted, no free blocks available");
        return nullptr;
    }
    
    void* block = freeList_.back();
    freeList_.pop_back();
    allocatedCount_.fetch_add(1, std::memory_order_relaxed);
    
    return block;
}

void MemoryPool::deallocate(void* ptr) {
    if (ptr == nullptr) {
        return;
    }
    
    // 验证指针是否属于此内存池
    char* charPtr = static_cast<char*>(ptr);
    if (charPtr < memory_ || charPtr >= memory_ + blockSize_ * blockCount_) {
        LOG_ERROR("Attempt to deallocate memory not belonging to this pool");
        return;
    }
    
    // 验证指针是否对齐到块边界
    size_t offset = charPtr - memory_;
    if (offset % blockSize_ != 0) {
        LOG_ERROR("Attempt to deallocate unaligned memory");
        return;
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    freeList_.push_back(ptr);
    allocatedCount_.fetch_sub(1, std::memory_order_relaxed);
}

MemoryPoolStats MemoryPool::getStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    MemoryPoolStats stats;
    stats.totalBlocks = blockCount_;
    stats.allocatedBlocks = allocatedCount_.load(std::memory_order_relaxed);
    stats.freeBlocks = freeList_.size();
    stats.blockSize = blockSize_;
    stats.totalMemory = blockSize_ * blockCount_;
    stats.usedMemory = stats.allocatedBlocks * blockSize_;
    
    return stats;
}

void MemoryPool::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    freeList_.clear();
    for (size_t i = 0; i < blockCount_; ++i) {
        freeList_.push_back(memory_ + i * blockSize_);
    }
    allocatedCount_.store(0, std::memory_order_relaxed);
    
    LOG_INFO("MemoryPool reset");
}

// ==================== BufferPool ====================

BufferPool::BufferPool(size_t smallCount, size_t mediumCount, size_t largeCount) {
    smallPool_ = std::make_unique<MemoryPool>(SMALL_BUFFER, smallCount);
    mediumPool_ = std::make_unique<MemoryPool>(MEDIUM_BUFFER, mediumCount);
    largePool_ = std::make_unique<MemoryPool>(LARGE_BUFFER, largeCount);
    
    LOG_INFO("BufferPool created with small=" + std::to_string(smallCount) +
             ", medium=" + std::to_string(mediumCount) +
             ", large=" + std::to_string(largeCount));
}

std::pair<void*, size_t> BufferPool::allocate(size_t size) {
    void* ptr = nullptr;
    size_t actualSize = 0;
    
    if (size <= SMALL_BUFFER) {
        ptr = smallPool_->allocate();
        actualSize = SMALL_BUFFER;
    } else if (size <= MEDIUM_BUFFER) {
        ptr = mediumPool_->allocate();
        actualSize = MEDIUM_BUFFER;
    } else if (size <= LARGE_BUFFER) {
        ptr = largePool_->allocate();
        actualSize = LARGE_BUFFER;
    } else {
        // 超大缓冲区，使用 new 分配
        LOG_WARN("Requested buffer size " + std::to_string(size) + 
                 " exceeds pool capacity, using heap allocation");
        ptr = new char[size];
        actualSize = size;
    }
    
    return {ptr, actualSize};
}

void BufferPool::deallocate(void* ptr, size_t size) {
    if (ptr == nullptr) {
        return;
    }
    
    if (size <= SMALL_BUFFER) {
        smallPool_->deallocate(ptr);
    } else if (size <= MEDIUM_BUFFER) {
        mediumPool_->deallocate(ptr);
    } else if (size <= LARGE_BUFFER) {
        largePool_->deallocate(ptr);
    } else {
        // 超大缓冲区，使用 delete 释放
        delete[] static_cast<char*>(ptr);
    }
}

std::vector<MemoryPoolStats> BufferPool::getStats() const {
    return {
        smallPool_->getStats(),
        mediumPool_->getStats(),
        largePool_->getStats()
    };
}

} // namespace hcs
