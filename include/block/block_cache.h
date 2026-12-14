#ifndef _TINY_LSM_BLOCK_BLOCK_CACHE_H_INCLUDED_
#define _TINY_LSM_BLOCK_BLOCK_CACHE_H_INCLUDED_

#include "block.h"
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <sys/types.h>
#include <unordered_map>
#include <utility>
#include <vector>

namespace tiny_lsm
{

// 定义缓存项
struct CacheItem
{

    int m_sstId;

    int m_blockId;

    std::shared_ptr<Block> m_cacheBlock;

    uint64_t m_accessCount; // 访问时间戳
};

// 自定义哈希函数
struct PairHash
{

    template <class T1, class T2>
    std::size_t operator()(const std::pair<T1, T2> &p) const
    {
        auto hash1 = std::hash<T1>{}(p.first);
        auto hash2 = std::hash<T2>{}(p.second);
        return hash1 ^ hash2;
    }
};

// 自定义相等比较函数
struct PairEqual
{

    template <class T1, class T2>
    bool operator()(const std::pair<T1, T2> &lhs,
                    const std::pair<T1, T2> &rhs) const
    {
        return lhs.first == rhs.first && lhs.second == rhs.second;
    }
};

// 定义缓存池
class BlockCache
{

public:

    BlockCache(size_t capacity, size_t k);

    ~BlockCache();

    // 获取缓存项
    std::shared_ptr<Block> get(int sstId, int blockId);

    // 插入缓存项
    void put(int sstId, int blockId, std::shared_ptr<Block> data);

    // 获取缓存命中率
    double hitRate() const;

private:

    size_t m_capacity; // 缓存容量

    size_t m_k; // LRU-K 中的 K 值

    mutable std::mutex m_mutex; // 互斥锁保护缓存池

    // 双向链表存储缓存项
    std::list<CacheItem> m_cacheListGreaterK;

    std::list<CacheItem> m_cacheListLessK;

    // 哈希表索引缓存项
    std::unordered_map<std::pair<int, int>, std::list<CacheItem>::iterator,
                       PairHash, PairEqual>
        m_cacheMap;

    // 更新缓存项的访问时间
    void updateAccessCount(std::list<CacheItem>::iterator it);

    // 记录请求数和命中数
    mutable size_t m_totalRequests = 0;

    mutable size_t m_hitRequests = 0;
};
} // namespace tiny_lsm


#endif
