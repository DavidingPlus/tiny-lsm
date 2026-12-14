#include "memtable/memtable.h"
#include "config/config.h"
#include "consts.h"
#include "iterator/iterator.h"
#include "skiplist/skiplist.h"
#include "sst/sst.h"
#include "spdlog/spdlog.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <sys/types.h>
#include <utility>
#include <vector>

namespace tiny_lsm
{

class BlockCache;

// MemTable implementation using PIMPL idiom
MemTable::MemTable()
    : m_frozenBytes(0)
{
    m_currentTable = std::make_shared<SkipList>();
}

MemTable::~MemTable() = default;

void MemTable::put_(const std::string &key, const std::string &value,
                    uint64_t trancId)
{
    // TODO: Lab2.1 无锁版本的 put
    // ? 直接调用 current_table 的 put 方法
}

void MemTable::put(const std::string &key, const std::string &value,
                   uint64_t trancId)
{
    // TODO: Lab2.1 有锁版本的 put
    // ? 加 cur_mtx 写锁后调用 put_()
    // ? 若 current_table 超过 LsmPerMemSizeLimit, 还需加 frozen_mtx 写锁并调用 frozen_cur_table_()
}

void MemTable::putBatch(
    const std::vector<std::pair<std::string, std::string>> &kvs,
    uint64_t trancId)
{
    // TODO: Lab2.1 有锁版本的 put_batch
    // ? 加 cur_mtx 写锁后遍历 kvs 依次调用 put_()
    // ? 结束后若超限则冻结当前表
}

SkipListIterator MemTable::cur_get_(const std::string &key, uint64_t trancId)
{
    // 检查当前活跃的memtable
    // TODO: Lab2.1 从活跃跳表中查询
    // ? 调用 current_table->get(), 找到则返回; 未找到则返回空迭代器
    return SkipListIterator{};
}

SkipListIterator MemTable::frozen_get_(const std::string &key,
                                       uint64_t trancId)
{
    // TODO: Lab2.1 从冻结跳表中查询
    // ? 遍历 frozen_tables (注意顺序：越靠前越新), 找到即返回
    // ? tranc_id 直接传递到 get() 即可
    return SkipListIterator{};
}

SkipListIterator MemTable::get(const std::string &key, uint64_t trancId)
{
    // TODO: Lab2.1 查询, 建议复用 cur_get_ 和 frozen_get_
    // ? 先加 cur_mtx 读锁查活跃表, 未命中则释放锁后加 frozen_mtx 读锁查冻结表
    return SkipListIterator{};
}

SkipListIterator MemTable::get_(const std::string &key, uint64_t trancId)
{
    // TODO: Lab2.1 查询, 无锁版本
    // ? 直接调用 cur_get_ 和 frozen_get_
    return SkipListIterator{};
}

std::vector<
    std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>>
MemTable::getBatch(const std::vector<std::string> &keys, uint64_t trancId)
{
    spdlog::trace("MemTable--get_batch with {} keys", keys.size());

    std::vector<
        std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>>
        results;
    results.reserve(keys.size());

    // 1. 先获取活跃表的锁
    std::shared_lock<std::shared_mutex> slock1(m_curMtx);
    for (size_t idx = 0; idx < keys.size(); idx++)
    {
        auto key = keys[idx];
        auto curRes = cur_get_(key, trancId);
        if (curRes.isValid())
        {
            // 值存在且不为空
            results.emplace_back(
                key, std::make_pair(curRes.getValue(), curRes.getTrancId()));
        }
        else
        {
            // 如果活跃表中未找到，先占位
            results.emplace_back(key, std::nullopt);
        }
    }

    // 2. 如果某些键在活跃表中未找到，还需要查找冻结表
    if (!std::any_of(results.begin(), results.end(), [](const auto &result)
                     {
                         return !result.second.has_value();
                     }))
    {
        return results;
    }

    slock1.unlock();                                         // 释放活跃表的锁
    std::shared_lock<std::shared_mutex> slock2(m_frozenMtx); // 获取冻结表的锁
    for (size_t idx = 0; idx < keys.size(); idx++)
    {
        if (results[idx].second.has_value())
        {
            continue; // 如果在活跃表中已经找到，则跳过
        }
        auto key = keys[idx];
        auto frozenResult = frozen_get_(key, trancId);
        if (frozenResult.isValid())
        {
            // 值存在且不为空
            results[idx] =
                std::make_pair(key, std::make_pair(frozenResult.getValue(),
                                                   frozenResult.getTrancId()));
        }
        else
        {
            results[idx] = std::make_pair(key, std::nullopt);
        }
    }

    return results;
}

void MemTable::remove_(const std::string &key, uint64_t trancId)
{
    // TODO: Lab2.1 无锁版本的remove
    // ? 在 LSM 中, 删除操作是写入空值, 调用 current_table->put(key, "", tranc_id)
}

void MemTable::remove(const std::string &key, uint64_t trancId)
{
    // TODO: Lab2.1 有锁版本的remove
    // ? 加 cur_mtx 写锁后调用 remove_()
    // ? 若超限则冻结当前表
}

void MemTable::removeBatch(const std::vector<std::string> &keys,
                           uint64_t trancId)
{
    // TODO: Lab2.1 有锁版本的remove_batch
    // ? 加 cur_mtx 写锁后遍历 keys 依次调用 remove_()
    // ? 结束后若超限则冻结当前表
}

void MemTable::clear()
{
    spdlog::info("MemTable--clear(): Clearing all tables");

    std::unique_lock<std::shared_mutex> lock1(m_curMtx);
    std::unique_lock<std::shared_mutex> lock2(m_frozenMtx);
    m_frozenTables.clear();
    m_currentTable->clear();
}

// 将最老的 memtable 写入 SST, 并返回控制类
std::shared_ptr<SST>
MemTable::flushLast(SSTBuilder &builder, std::string &sstPath, size_t sstId,
                    std::vector<uint64_t> &flushedTrancIds,
                    std::shared_ptr<BlockCache> blockCache)
{
    spdlog::debug("MemTable--flush_last(): Starting to flush memtable to SST{}",
                  sstId);

    // 由于 flush 后需要移除最老的 memtable, 因此需要加写锁
    std::unique_lock<std::shared_mutex> lock(m_frozenMtx);

    uint64_t maxTrancId = 0;
    uint64_t minTrancId = UINT64_MAX;

    if (m_frozenTables.empty())
    {
        // 如果当前表为空，直接返回nullptr
        if (m_currentTable->getSize() == 0)
        {
            spdlog::debug(
                "MemTable--flush_last(): Current table is empty, returning null");

            return nullptr;
        }
        // 将当前表加入到frozen_tables头部
        m_frozenTables.push_front(m_currentTable);
        m_frozenBytes += m_currentTable->getSize();
        // 创建新的空表作为当前表
        m_currentTable = std::make_shared<SkipList>();
    }

    // 将最老的 memtable 写入 SST
    std::shared_ptr<SkipList> table = m_frozenTables.back();
    m_frozenTables.pop_back();
    m_frozenBytes -= table->getSize();

    std::vector<std::tuple<std::string, std::string, uint64_t>> flushData =
        table->flush();
    for (auto &[k, v, t] : flushData)
    {
        if (k == "" && v == "")
        {
            flushedTrancIds.push_back(t);
        }
        maxTrancId = (std::max)(t, maxTrancId);
        minTrancId = (std::min)(t, minTrancId);
        builder.add(k, v, t);
    }
    auto sst = builder.build(sstId, sstPath, blockCache);

    spdlog::info("MemTable--flush_last(): SST{} built successfully at '{}'",
                 sstId, sstPath);

    return sst;
}

void MemTable::frozen_cur_table_()
{
    // TODO: Lab2.1 冻结活跃表（无锁版本）
    // ? 将 current_table 移入 frozen_tables 头部, 并更新 frozen_bytes
    // ? 创建新的空 SkipList 作为 current_table
}

void MemTable::frozenCurTable()
{
    // TODO: Lab2.1 冻结活跃表（有锁版本）
    // ? 加 cur_mtx 和 frozen_mtx 写锁后调用 frozen_cur_table_()
}

size_t MemTable::getCurSize()
{
    std::shared_lock<std::shared_mutex> slock(m_curMtx);
    return m_currentTable->getSize();
}

size_t MemTable::getFrozenSize()
{
    std::shared_lock<std::shared_mutex> slock(m_frozenMtx);
    return m_frozenBytes;
}

size_t MemTable::getTotalSize()
{
    std::shared_lock<std::shared_mutex> slock1(m_curMtx);
    std::shared_lock<std::shared_mutex> slock2(m_frozenMtx);
    return getFrozenSize() + getCurSize();
}

// TODO: 需要进一步判断这里的 HeapIterator 能否跳过删除元素
HeapIterator MemTable::begin(uint64_t trancId)
{
    // TODO: Lab2.2 MemTable 的迭代器
    // ? 加 cur_mtx 和 frozen_mtx 读锁, 遍历所有表收集 SearchItem
    // ? 每个 item 包含 key, value, table_idx, 0, tranc_id
    // ? 过滤 tranc_id 不可见的记录 (tranc_id != 0 && iter.get_tranc_id() > tranc_id)
    // ? 返回 HeapIterator(item_vec, tranc_id)
    return {};
}

HeapIterator MemTable::end()
{
    // TODO: Lab2.2 MemTable 的迭代器
    // ? 加读锁后返回空 HeapIterator
    return HeapIterator{};
}

HeapIterator MemTable::itersPreffix(const std::string &preffix,
                                    uint64_t trancId)
{
    // TODO: Lab2.3 MemTable 的前缀迭代器
    // ? 加读锁, 对所有表调用 begin_preffix/end_preffix 遍历前缀范围
    // ? 过滤事务可见性, 同 key 只保留最新版本
    return {};
}

std::optional<std::pair<HeapIterator, HeapIterator>>
MemTable::itersMonotonyPredicate(
    uint64_t trancId, std::function<int(const std::string &)> predicate)
{
    // TODO: Lab2.3 MemTable 的谓词查询迭代器起始范围
    // ? 加读锁, 对所有表调用 iters_monotony_predicate 获取结果
    // ? 过滤事务可见性, 同 key 只保留最新版本
    // ? 若结果为空返回 nullopt; 否则返回 make_pair(HeapIterator(item_vec, tranc_id, true), HeapIterator{})
    return std::nullopt;
}
} // namespace tiny_lsm
