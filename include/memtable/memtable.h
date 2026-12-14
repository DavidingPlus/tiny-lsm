#ifndef _TINY_LSM_MEMTABLE_MEMTABLE_H_INCLUDED_
#define _TINY_LSM_MEMTABLE_MEMTABLE_H_INCLUDED_

#include "iterator/iterator.h"
#include "skiplist/skiplist.h"
#include <cstddef>
#include <functional>
#include <iostream>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <utility>

namespace tiny_lsm
{

class BlockCache;
class SST;
class SSTBuilder;
class TranContext;

class MemTable
{
    friend class TranContext;
    friend class HeapIterator;

private:

    void put_(const std::string &key, const std::string &value,
              uint64_t trancId);

    SkipListIterator get_(const std::string &key, uint64_t trancId);

    SkipListIterator cur_get_(const std::string &key, uint64_t trancId);

    SkipListIterator frozen_get_(const std::string &key, uint64_t trancId);

    void remove_(const std::string &key, uint64_t trancId);

    void frozen_cur_table_(); // _ 表示不需要锁的版本

public:

    MemTable();

    ~MemTable();

    void put(const std::string &key, const std::string &value, uint64_t trancId);

    void putBatch(const std::vector<std::pair<std::string, std::string>> &kvs,
                  uint64_t trancId);

    SkipListIterator get(const std::string &key, uint64_t trancId);

    std::vector<
        std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>>
    getBatch(const std::vector<std::string> &keys, uint64_t trancId);

    void remove(const std::string &key, uint64_t trancId);

    void removeBatch(const std::vector<std::string> &keys, uint64_t trancId);

    void clear();

    std::shared_ptr<SST> flushLast(SSTBuilder &builder, std::string &sstPath,
                                   size_t sstId,
                                   std::vector<uint64_t> &flushedTrancIds,
                                   std::shared_ptr<BlockCache> blockCache);

    void frozenCurTable();

    size_t getCurSize();

    size_t getFrozenSize();

    size_t getTotalSize();

    HeapIterator begin(uint64_t trancId);

    HeapIterator itersPreffix(const std::string &preffix, uint64_t trancId);

    std::optional<std::pair<HeapIterator, HeapIterator>>
    itersMonotonyPredicate(uint64_t trancId,
                           std::function<int(const std::string &)> predicate);

    HeapIterator end();

private:

    std::shared_ptr<SkipList> m_currentTable;

    std::list<std::shared_ptr<SkipList>> m_frozenTables;

    size_t m_frozenBytes;

    std::shared_mutex m_frozenMtx; // 冻结表的锁

    std::shared_mutex m_curMtx; // 活跃表的锁
};
} // namespace tiny_lsm


#endif
