#ifndef _TINY_LSM_LSM_ENGINE_H_INCLUDED_
#define _TINY_LSM_LSM_ENGINE_H_INCLUDED_

#include "memtable/memtable.h"
#include "sst/sst.h"
#include "compact.h"
#include "transaction.h"
#include "two_merge_iterator.h"
#include "vlog/vlog.h"
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace tiny_lsm
{

class LevelIterator;

class LSMEngine : public std::enable_shared_from_this<LSMEngine>
{

public:

    std::string m_dataDir;

    MemTable m_memtable;

    std::map<size_t, std::deque<size_t>> m_levelSstIds;

    std::unordered_map<size_t, std::shared_ptr<SST>> m_ssts;

    std::shared_mutex m_sstsMtx;

    std::shared_ptr<BlockCache> m_blockCache;

    std::shared_ptr<VLog> m_vlog;

    std::weak_ptr<TranManager> m_tranManager;

    size_t m_nextSstId = 0;

    size_t m_curMaxLevel = 0;

public:

    LSMEngine(std::string path);

    ~LSMEngine();

    std::optional<std::pair<std::string, uint64_t>> get(const std::string &key,
                                                        uint64_t trancId);

    std::vector<
        std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>>
    getBatch(const std::vector<std::string> &keys, uint64_t trancId);

    std::optional<std::pair<std::string, uint64_t>>
    sst_get_(const std::string &key, uint64_t trancId);

    // 如果触发了刷盘, 返回当前刷入sst的最大事务id
    uint64_t put(const std::string &key, const std::string &value,
                 uint64_t trancId);

    uint64_t
    putBatch(const std::vector<std::pair<std::string, std::string>> &kvs,
             uint64_t trancId);

    uint64_t remove(const std::string &key, uint64_t trancId);

    uint64_t removeBatch(const std::vector<std::string> &keys,
                         uint64_t trancId);

    void clear();

    uint64_t flush();

    std::string getSstPath(size_t sstId, size_t targetLevel);

    std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>>
    lsmItersMonotonyPredicate(
        uint64_t trancId, std::function<int(const std::string &)> predicate);

    LevelIterator begin(uint64_t trancId);

    LevelIterator end();

    static size_t getSstSize(size_t level);

    void setTranManager(std::shared_ptr<TranManager> tranManager);

private:

    void fullCompact(size_t srcLevel);

    std::vector<std::shared_ptr<SST>>
    fullL0L1Compact(std::vector<size_t> &l0Ids, std::vector<size_t> &l1Ids);

    std::vector<std::shared_ptr<SST>>
    fullCommonCompact(std::vector<size_t> &lxIds, std::vector<size_t> &lyIds,
                      size_t levelY);

    std::vector<std::shared_ptr<SST>> genSstFromIter(BaseIterator &iter,
                                                     size_t targetSstSize,
                                                     size_t targetLevel);
};

class LSM
{

private:

    std::shared_ptr<LSMEngine> m_engine;

    std::shared_ptr<TranManager> m_tranManager;

public:

    LSM(std::string path);

    ~LSM();

    std::optional<std::string> get(const std::string &key);

    std::vector<std::pair<std::string, std::optional<std::string>>>
    getBatch(const std::vector<std::string> &keys);

    void put(const std::string &key, const std::string &value);

    void putBatch(const std::vector<std::pair<std::string, std::string>> &kvs);

    void remove(const std::string &key);

    void removeBatch(const std::vector<std::string> &keys);

    using LSMIterator = LevelIterator;

    LSMIterator begin(uint64_t trancId);

    LSMIterator end();

    std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>>
    lsmItersMonotonyPredicate(
        uint64_t trancId, std::function<int(const std::string &)> predicate);

    void clear();

    void flush();

    void flushAll();

    // 开启一个事务
    std::shared_ptr<TranContext>
    beginTran(const IsolationLevel &isolationLevel);

    // 重设日志级别
    void setLogLevel(const std::string &level);
};
} // namespace tiny_lsm


#endif
