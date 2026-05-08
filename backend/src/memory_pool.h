#ifndef MEMORY_POOL_H
#define MEMORY_POOL_H

#include <cstddef>
#include <vector>
#include <mutex>
#include <memory>
#include <atomic>
#include "logger.h"

namespace hcs {

/**
 * 内存池统计信息
 */
struct MemoryPoolStats {
    size_t totalBlocks;      // 总内存块数
    size_t allocatedBlocks;  // 已分配块数
    size_t freeBlocks;       // 空闲块数
    size_t blockSize;        // 每块大小
    size_t totalMemory;      // 总内存大小
    size_t usedMemory;       // 已使用内存
};

/**
 * 固定大小内存池
 * 预分配固定大小的内存块，减少动态分配开销
 */
class MemoryPool {
public:
    /**
     * 构造函数
     * @param blockSize 每个内存块的大小
     * @param blockCount 预分配的内存块数量
     */
    MemoryPool(size_t blockSize, size_t blockCount);
    
    ~MemoryPool();
    
    // 禁止拷贝
    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;
    
    /**
     * 分配一个内存块
     * @return 内存块指针，如果池已满则返回nullptr
     */
    void* allocate();
    
    /**
     * 释放一个内存块
     * @param ptr 要释放的内存块指针
     */
    void deallocate(void* ptr);
    
    /**
     * 获取统计信息
     */
    MemoryPoolStats getStats() const;
    
    /**
     * 重置内存池
     */
    void reset();
    
    /**
     * 获取内存块大小
     */
    size_t getBlockSize() const { return blockSize_; }
    
    /**
     * 获取总块数
     */
    size_t getBlockCount() const { return blockCount_; }

private:
    size_t blockSize_;           // 每块大小
    size_t blockCount_;          // 总块数
    char* memory_;               // 原始内存
    std::vector<void*> freeList_; // 空闲块列表
    std::atomic<size_t> allocatedCount_; // 已分配数量
    mutable std::mutex mutex_;
};

/**
 * 缓冲区内存池 - 用于网络I/O缓冲区
 * 支持不同大小的缓冲区
 */
class BufferPool {
public:
    // 缓冲区大小等级
    static constexpr size_t SMALL_BUFFER = 1024;      // 1KB
    static constexpr size_t MEDIUM_BUFFER = 4096;     // 4KB
    static constexpr size_t LARGE_BUFFER = 16384;     // 16KB
    
    /**
     * 构造函数
     * @param smallCount 小缓冲区数量
     * @param mediumCount 中缓冲区数量
     * @param largeCount 大缓冲区数量
     */
    BufferPool(size_t smallCount = 1024, 
               size_t mediumCount = 512, 
               size_t largeCount = 128);
    
    ~BufferPool() = default;
    
    /**
     * 分配指定大小的缓冲区
     * @param size 请求的大小
     * @return 缓冲区指针和实际大小
     */
    std::pair<void*, size_t> allocate(size_t size);
    
    /**
     * 释放缓冲区
     * @param ptr 缓冲区指针
     * @param size 缓冲区大小
     */
    void deallocate(void* ptr, size_t size);
    
    /**
     * 获取所有池的统计信息
     */
    std::vector<MemoryPoolStats> getStats() const;

private:
    std::unique_ptr<MemoryPool> smallPool_;
    std::unique_ptr<MemoryPool> mediumPool_;
    std::unique_ptr<MemoryPool> largePool_;
};

} // namespace hcs

#endif // MEMORY_POOL_H
