#include "lsm/engine.h"
#include "lsm/transaction.h"
#include "utils/files.h"
#include "utils/set_operation.h"
#include "spdlog/spdlog.h"
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

namespace tiny_lsm
{

inline std::string isolationLevelToString(const IsolationLevel &level)
{
    switch (level)
    {
    case IsolationLevel::READ_UNOP_COMMITTED:
        return "READ_UNOP_COMMITTED";
    case IsolationLevel::READ_OP_COMMITTED:
        return "READ_OP_COMMITTED";
    case IsolationLevel::REPEATABLE_READ:
        return "REPEATABLE_READ";
    case IsolationLevel::SERIALIZABLE:
        return "SERIALIZABLE";
    default:
        return "UNKNOWN";
    }
}

// *********************** TranContext ***********************
TranContext::TranContext(uint64_t trancId, std::shared_ptr<LSMEngine> engine,
                         std::shared_ptr<TranManager> tranManager,
                         const enum IsolationLevel &isolationLevel)
    : m_trancId(trancId)
    , m_engine(std::move(engine))
    , m_tranManager(tranManager)
    , m_isolationLevel(isolationLevel)
{
    m_operations.emplace_back(Record::createRecord(m_trancId));
}

void TranContext::put(const std::string &key, const std::string &value)
{
    spdlog::trace("LSM--"
                  "lsm_iters_monotony_predicate: Starting query for tranc_id={}",
                  this->m_trancId);

    auto isolationLevel = getIsolationLevel();

    // 所有隔离级别都需要先写入 operations 中
    m_operations.emplace_back(Record::putRecord(this->m_trancId, key, value));

    if (isolationLevel == IsolationLevel::READ_UNOP_COMMITTED)
    {
        // 1 如果隔离级别是 READ_UNOP_COMMITTED, 直接写入 memtable
        // 先查询以前的记录, 因为回滚时可能需要
        auto prevRecord = m_engine->get(key, 0);
        m_rollbackMap[key] = prevRecord;
        m_engine->put(key, value, m_trancId);

        spdlog::trace(
            "TranContext--READ_UNOP_COMMITTED: put({}, {}) applied to memtable",
            key, value);

        return;
    }

    // 2 其他隔离级别需要 暂存到 temp_map_ 中, 统一提交后才在数据库中生效
    m_tempMap[key] = value;

    spdlog::trace("TranContext--{}: put({}, {}) stored in temp map",
                  isolationLevelToString(m_isolationLevel), key, value);
}

void TranContext::remove(const std::string &key)
{
    spdlog::trace("TranContext--remove({}) called, tranc_id={}", key, m_trancId);

    auto isolationLevel = getIsolationLevel();

    // 所有隔离级别都需要先写入 operations 中
    m_operations.emplace_back(Record::deleteRecord(this->m_trancId, key));

    if (isolationLevel == IsolationLevel::READ_UNOP_COMMITTED)
    {
        // 1 如果隔离级别是 READ_UNOP_COMMITTED, 直接写入 memtable
        // 先查询以前的记录, 因为回滚时可能需要
        auto prevRecord = m_engine->get(key, 0);
        m_rollbackMap[key] = prevRecord;
        m_engine->remove(key, m_trancId);

        spdlog::trace(
            "TranContext--READ_UNOP_COMMITTED: remove({}) applied to memtable",
            key);

        return;
    }

    // 2 其他隔离级别需要 暂存到 temp_map_ 中, 统一提交后才在数据库中生效
    m_tempMap[key] = "";
    spdlog::trace("TranContext--{}: remove({}) stored in temp map",
                  isolationLevelToString(m_isolationLevel), key);
}

std::optional<std::string> TranContext::get(const std::string &key)
{
    spdlog::trace("TranContext--get({}) called, tranc_id={}", key, m_trancId);

    auto isolationLevel = getIsolationLevel();

    // 1 所有隔离级别先就近在当前操作的临时缓存中查找
    if (m_tempMap.find(key) != m_tempMap.end())
    {
        // READ_UNOP_COMMITTED 随单次操作更新数据库, 不需要最后的统一更新
        // 这一步骤肯定会自然跳过的
        spdlog::trace("TranContext--{}: get({}) found in temp map",
                      isolationLevelToString(isolationLevel), key);

        return m_tempMap[key];
    }

    // 2 否则使用 engine 查询
    std::optional<std::pair<std::string, uint64_t>> query;
    if (isolationLevel == IsolationLevel::READ_UNOP_COMMITTED)
    {
        // 2.1 如果隔离级别是 READ_UNOP_COMMITTED, 使用 engine
        // 查询时不需要判断 tranc_id, 直接获取最新值
        query = m_engine->get(key, 0);
    }
    else if (isolationLevel == IsolationLevel::READ_OP_COMMITTED)
    {
        // 2.2 如果隔离级别是 READ_OP_COMMITTED, 使用 engine
        // 查询时判断 tranc_id
        query = m_engine->get(key, this->m_trancId);
    }
    else
    {
        // 2.2 如果隔离级别是 SERIALIZABLE 或 REPEATABLE_READ, 第一次使用 engine
        // 查询后还需要暂存
        if (m_readMap.find(key) != m_readMap.end())
        {
            query = m_readMap[key];
        }
        else
        {
            query = m_engine->get(key, this->m_trancId);
            m_readMap[key] = query;
        }
    }
    if (query.has_value())
    {
        spdlog::trace("TranContext--{}: get({}) returned value={}",
                      isolationLevelToString(isolationLevel), key,
                      query->first);
    }
    else
    {
        spdlog::trace("TranContext--{}: get({}) returned no value",
                      isolationLevelToString(isolationLevel), key);
    }

    return query.has_value() ? std::make_optional(query->first) : std::nullopt;
}

bool TranContext::commit(bool testFail)
{
    spdlog::info("TranContext--commit(): Starting commit for transaction ID={}",
                 m_trancId);

    auto isolationLevel = getIsolationLevel();

    if (isolationLevel == IsolationLevel::READ_UNOP_COMMITTED)
    {
        // READ_UNOP_COMMITTED 随单次操作更新数据库, 不需要最后的统一更新
        // 因此也不需要使用到后面的锁保证正确性
        m_operations.emplace_back(Record::commitRecord(this->m_trancId));

        // 先刷入wal
        auto tranManager = m_tranManager.lock();
        auto walSuccess = tranManager->writeToWal(m_operations);

        if (!walSuccess)
        {
            spdlog::error(
                "TranContext--commit(): Failed to write WAL for transaction ID={}",
                m_trancId);

            throw std::runtime_error("write to wal failed");
        }
        m_engine->m_memtable.put_("", "", m_trancId);
        m_isCommited = true;
        tranManager->addReadyToFlushTrancId(m_trancId,
                                            TransactionState::OP_COMMITTED);

        spdlog::info(
            "TranContext--commit(): Transaction ID={} committed successfully",
            m_trancId);

        return true;
    }

    // commit 需要检查所有的操作是否合法

    // 遍历所有的记录, 判断是否合法

    // TODO: 目前为检查冲突, 全局获取了读锁, 后续考虑性能优化方案

    MemTable &memtable = m_engine->m_memtable;
    std::unique_lock<std::shared_mutex> wlock1(memtable.m_frozenMtx);
    std::unique_lock<std::shared_mutex> wlock2(memtable.m_curMtx);

    auto tranManager = m_tranManager.lock();

    if (isolationLevel == IsolationLevel::REPEATABLE_READ ||
        isolationLevel == IsolationLevel::SERIALIZABLE)
    {
        // REPEATABLE_READ 需要校验冲突
        // TODO: 目前 SERIALIZABLE 还没有实现, 逻辑和 REPEATABLE_READ 相同

        // 只要需要校验的 隔离级别 需要加sst的锁
        std::shared_lock<std::shared_mutex> rlock3(m_engine->m_sstsMtx);

        for (auto &[k, v] : m_tempMap)
        {
            // 步骤1: 先在内存表中判断该 key 是否冲突

            // ! 注意第二个参数设置为0, 表示忽略事务可见性的查询
            auto res = memtable.get_(k, 0);
            if (res.isValid() && res.getTrancId() > m_trancId)
            {
                // 数据库中存在相同的 key , 且其 tranc_id 大于当前 tranc_id
                // 表示更晚创建的事务修改了相同的key, 并先提交, 发生了冲突
                // 需要终止事务
                m_isAborted = true;
                tranManager->addReadyToFlushTrancId(m_trancId,
                                                    TransactionState::ABORTED);

                spdlog::warn("TranContext--commit(): Conflict detected on key={}, "
                             "aborting transaction ID={}",
                             k, m_trancId);

                return false;
            }
            else
            {
                // 步骤2: 判断sst中是否是否存在冲突
                if (tranManager->getMaxFlushedTrancId() <= m_trancId)
                {
                    // sst 中最大的 tranc_id 小于当前 tranc_id, 没有冲突
                    continue;
                }

                // 否则要查询具体的key是否冲突
                // ! 注意第二个参数设置为0, 表示忽略事务可见性的查询
                auto res = m_engine->sst_get_(k, 0);
                if (res.has_value())
                {
                    auto [v, trancId] = res.value();
                    if (trancId > m_trancId)
                    {
                        // 数据库中存在相同的 key , 且其 tranc_id 大于当前 tranc_id
                        // 表示更晚创建的事务修改了相同的key, 并先提交, 发生了冲突
                        // 需要终止事务
                        m_isAborted = true;
                        tranManager->addReadyToFlushTrancId(m_trancId,
                                                            TransactionState::ABORTED);

                        spdlog::warn("TranContext--commit(): SST conflict on key={}, "
                                     "aborting transaction ID={}",
                                     k, m_trancId);

                        return false;
                    }
                }
            }
        }
    }

    // 其他隔离级别不检查, 直接运行到这里

    // 校验全部通过, 可以刷入
    m_operations.emplace_back(Record::commitRecord(this->m_trancId));

    // 先刷入wal
    auto walSuccess = tranManager->writeToWal(m_operations);

    if (!walSuccess)
    {
        spdlog::error(
            "TranContext--commit(): Failed to write WAL for transaction ID={}",
            m_trancId);

        throw std::runtime_error("write to wal failed");
    }

    // 将暂存数据应用到数据库
    if (!testFail)
    {
        // 这里是手动调用 memtable 的无锁版本的 put_, 因为之前手动加了写锁
        for (auto &[k, v] : m_tempMap)
        {
            memtable.put_(k, v, m_trancId);
        }
        memtable.put_("", "", m_trancId);
    }

    m_isCommited = true;
    tranManager->addReadyToFlushTrancId(m_trancId,
                                        TransactionState::OP_COMMITTED);

    spdlog::info(
        "TranContext--commit(): Transaction ID={} committed successfully",
        m_trancId);

    return true;
}

bool TranContext::abort()
{
    auto isolationLevel = getIsolationLevel();
    spdlog::info("TranContext--abort(): Aborting transaction ID={}", m_trancId);

    auto tranManager = m_tranManager.lock();

    if (isolationLevel == IsolationLevel::READ_UNOP_COMMITTED)
    {
        // 需要手动恢复之前的更改
        // TODO: 需要使用批量化操作优化性能
        for (auto &[k, res] : m_rollbackMap)
        {
            if (res.has_value())
            {
                m_engine->put(k, res.value().first, res.value().second);
            }
            else
            {
                // 之前本就不存在, 需要移除当前事务的新增操作
                m_engine->remove(k, m_trancId);
            }
        }
        m_isAborted = true;
        tranManager->addReadyToFlushTrancId(m_trancId,
                                            TransactionState::ABORTED);

        spdlog::info("TranContext--abort(): Transaction ID={} aborted", m_trancId);

        return true;
    }
    // ! 由于目前 records 是在 commit 时统一刷入 wal 的, 因此这个情况下, abort
    // ! 简单丢弃 operations 即可 ! 后续会将 records 分批次写入 wal
    // ! 这时就需要加上 ! rollback 标记了, 执行下面注释的逻辑

    // operations.emplace_back(Record::rollbackRecord(this->tranc_id_));
    // // 先刷入wal
    // auto wal_success = tranManager->write_to_wal(operations);

    // if (!wal_success) {
    //   throw std::runtime_error("write to wal failed");
    // }

    m_isAborted = true;
    tranManager->addReadyToFlushTrancId(m_trancId,
                                        TransactionState::ABORTED);
    return true;
}

enum IsolationLevel TranContext::getIsolationLevel()
{
    return m_isolationLevel;
}

// *********************** TranManager ***********************
TranManager::TranManager(std::string dataDir)
    : m_dataDir(dataDir)
{
    auto filePath = getTrancIdFilePath();

    // 判断文件是否存在

    if (!std::filesystem::exists(filePath))
    {
        m_trancIdFile = FileObj::open(filePath, true);
        m_flushedTrancIds.insert(0);
    }
    else
    {
        m_trancIdFile = FileObj::open(filePath, false);
        readTrancIdFile();
    }
}

void TranManager::initNewWal()
{
    spdlog::info("TranManager--init_new_wal(): Cleaning up old WAL files");

    // TODO: 1 和 4096 应该统一用宏定义
    // 先清理掉所有 wal. 开头的文件, 因为其已经被重放过了
    for (const auto &entry : std::filesystem::directory_iterator(m_dataDir))
    {
        if (entry.path().filename().string().find("wal.") == 0)
        {
            std::filesystem::remove(entry.path());
        }
    }
    m_wal = std::make_shared<WAL>(m_dataDir, 128, getMaxFlushedTrancId(), 1,
                                  4096);
    m_flushedTrancIds.clear();
    m_flushedTrancIds.insert(m_nextTransactionId.load() - 1);
    spdlog::info("TranManager--init_new_wal(): New WAL initialized");
}

void TranManager::setEngine(std::shared_ptr<LSMEngine> engine)
{
    m_engine = std::move(engine);
}

TranManager::~TranManager()
{
    writeTrancIdFile();
}

void TranManager::writeTrancIdFile()
{
    // 共4个8字节的整型id记录
    // std::atomic<uint64_t> nextTransactionId_;
    // std::atomic<uint64_t> max_flushed_tranc_id_;
    // std::atomic<uint64_t> checkpoint_tranc_id_;

    int bufferSize = sizeof(uint64_t) * (m_flushedTrancIds.size() + 2);
    std::vector<uint8_t> buf(bufferSize, 0);
    uint64_t nextTransactionId = m_nextTransactionId.load();
    uint64_t trancSize = m_flushedTrancIds.size();
    memcpy(buf.data(), &nextTransactionId, sizeof(uint64_t));
    memcpy(buf.data() + sizeof(uint64_t), &trancSize, sizeof(uint64_t));
    int offset = sizeof(uint64_t) * 2;
    for (auto &trancId : m_flushedTrancIds)
    {
        memcpy(buf.data() + offset, &trancId, sizeof(uint64_t));
        offset += sizeof(uint64_t);
    }

    m_trancIdFile.write(0, buf);
    m_trancIdFile.sync();
}

void TranManager::readTrancIdFile()
{
    m_nextTransactionId = m_trancIdFile.readUint64(0);
    uint64_t size = m_trancIdFile.readUint64(sizeof(uint64_t));
    int offset = sizeof(uint64_t) * 2;
    for (int i = 0; i < size; i++)
    {
        uint64_t flushedId = m_trancIdFile.readUint64(offset);
        m_flushedTrancIds.insert(flushedId);
        offset += sizeof(uint64_t);
    }
}

void TranManager::addReadyToFlushTrancId(uint64_t trancId,
                                         TransactionState state)
{
    std::unique_lock lock(m_mutex);
    m_readyToFlushTrancIds[trancId] = state;
}

void TranManager::addFlushedTrancId(uint64_t trancId)
{
    std::unique_lock lock(m_mutex);
    std::vector<uint64_t> needRemove;
    for (auto &[readyId, state] : m_readyToFlushTrancIds)
    {
        if (readyId < trancId && state == TransactionState::ABORTED)
        {
            m_flushedTrancIds.insert(readyId);
            needRemove.push_back(readyId);
        }
        else if (readyId == trancId)
        {
            m_flushedTrancIds.insert(readyId);
            needRemove.push_back(readyId);
            break;
        }
    }
    for (auto id : needRemove)
    {
        m_readyToFlushTrancIds.erase(id);
    }

    m_flushedTrancIds = compressSet<uint64_t>(m_flushedTrancIds);
}

uint64_t TranManager::getNextTransactionId()
{
    return m_nextTransactionId.fetch_add(1);
}

std::set<uint64_t> &TranManager::getFlushedTrancIds()
{
    return m_flushedTrancIds;
}

uint64_t TranManager::getMaxFlushedTrancId()
{
    // 需保证 size 至少为1
    return *m_flushedTrancIds.rbegin();
}

uint64_t TranManager::getCheckpointTrancId()
{
    // 需保证 size 至少为1
    return *m_flushedTrancIds.begin();
}

std::shared_ptr<TranContext>
TranManager::newTranc(const IsolationLevel &isolationLevel)
{
    spdlog::debug("TranManager--new_tranc(): Creating new transaction with "
                  "isolation level={}",
                  static_cast<int>(isolationLevel));

    // 获取锁
    std::unique_lock<std::mutex> lock(m_mutex);

    auto trancId = getNextTransactionId();
    m_activeTrans[trancId] = std::make_shared<TranContext>(
        trancId, m_engine, shared_from_this(), isolationLevel);

    spdlog::debug("TranManager--new_tranc(): Created transaction ID={} with "
                  "isolation level={}",
                  trancId, static_cast<int>(isolationLevel));

    return m_activeTrans[trancId];
}

std::string TranManager::getTrancIdFilePath()
{
    if (m_dataDir.empty())
    {
        m_dataDir = "./";
    }
    return m_dataDir + "/tranc_id";
}

std::map<uint64_t, std::vector<Record>> TranManager::checkRecover()
{
    spdlog::info("TranManager--check_recover(): Starting recovery from WAL");

    std::map<uint64_t, std::vector<Record>> walRecords =
        WAL::recover(m_dataDir, *m_flushedTrancIds.begin());

    spdlog::info("TranManager--check_recover(): Recovered {} transactions",
                 walRecords.size());

    return walRecords;
}

bool TranManager::writeToWal(const std::vector<Record> &records)
{
    spdlog::trace("TranManager--write_to_wal(): Writing {} records to WAL",
                  records.size());

    try
    {
        m_wal->log(records, true);
    }
    catch (const std::exception &e)
    {
        spdlog::error("TranManager--write_to_wal(): Exception occurred: {}",
                      e.what());

        return false;
    }

    spdlog::trace(
        "TranManager--write_to_wal(): Successfully wrote {} records to WAL",
        records.size());

    return true;
}

// void TranManager::flusher() {
//   while (flush_thread_running_.load()) {
//     std::this_thread::sleep_for(std::chrono::seconds(1));
//     write_tranc_id_file();
//   }
// }
} // namespace tiny_lsm
