#include "block/block_cache.h"
#include "block/block.h"
#include <chrono>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace tiny_lsm
{
BlockCache::BlockCache(size_t capacity, size_t k)
    : m_capacity(capacity)
    , m_k(k)
{
}

BlockCache::~BlockCache() = default;

std::shared_ptr<Block> BlockCache::get(int sstId, int blockId)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    ++m_totalRequests; // 增加总请求数
    auto key = std::make_pair(sstId, blockId);
    auto it = m_cacheMap.find(key);
    if (it == m_cacheMap.end())
    {
        return nullptr; // 缓存未命中
    }

    ++m_hitRequests; // 增加命中请求数
    // 更新访问次数
    updateAccessCount(it->second);

    return it->second->m_cacheBlock;
}

void BlockCache::put(int sstId, int blockId, std::shared_ptr<Block> block)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    auto key = std::make_pair(sstId, blockId);
    auto it = m_cacheMap.find(key);

    if (it != m_cacheMap.end())
    {
        // 更新已有缓存项
        // ! 照理说 Block 类的数据是不可变的，这里的更新分支应该不会存在,
        // 只是debug用
        it->second->m_cacheBlock = block;
        updateAccessCount(it->second);
    }
    else
    {
        // 插入新缓存项
        if (m_cacheMap.size() >= m_capacity)
        {
            // 移除最久未使用的缓存项
            if (!m_cacheListLessK.empty())
            {
                // 优先从 cache_list_less_k 中移除
                m_cacheMap.erase(std::make_pair(m_cacheListLessK.back().m_sstId,
                                                m_cacheListLessK.back().m_blockId));
                m_cacheListLessK.pop_back();
            }
            else
            {
                m_cacheMap.erase(std::make_pair(m_cacheListGreaterK.back().m_sstId,
                                                m_cacheListGreaterK.back().m_blockId));
                m_cacheListGreaterK.pop_back();
            }
        }

        CacheItem item = {sstId, blockId, block, 1};
        m_cacheListLessK.push_front(item);
        m_cacheMap[key] = m_cacheListLessK.begin();
    }
}

double BlockCache::hitRate() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_totalRequests == 0
               ? 0.0
               : static_cast<double>(m_hitRequests) / m_totalRequests;
}

void BlockCache::updateAccessCount(std::list<CacheItem>::iterator it)
{
    ++it->m_accessCount;
    if (it->m_accessCount < m_k)
    {
        // 更新后仍然位于cache_list_less_k
        // 重新置于cache_list_less_k头部
        m_cacheListLessK.splice(m_cacheListLessK.begin(), m_cacheListLessK, it);
    }
    else if (it->m_accessCount == m_k)
    {
        // 更新后满足k次访问, 升级链表
        // 从 cache_list_less_k 移动到 cache_list_greater_k 头部
        auto item = *it;
        m_cacheListLessK.erase(it);
        m_cacheListGreaterK.push_front(item);
        m_cacheMap[std::make_pair(item.m_sstId, item.m_blockId)] =
            m_cacheListGreaterK.begin();
    }
    else if (it->m_accessCount > m_k)
    {
        // 本来就位于 cache_list_greater_k
        // 移动到 cache_list_greater_k 头部
        m_cacheListGreaterK.splice(m_cacheListGreaterK.begin(),
                                   m_cacheListGreaterK, it);
    }
}
} // namespace tiny_lsm
