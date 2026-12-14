#ifndef _TINY_LSM_LSM_TRANSACTION_H_INCLUDED_
#define _TINY_LSM_LSM_TRANSACTION_H_INCLUDED_

#include "utils/files.h"
#include "wal/wal.h"
#include <atomic>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace tiny_lsm
{

enum class IsolationLevel
{
    READ_UNOP_COMMITTED,
    READ_OP_COMMITTED,
    REPEATABLE_READ,
    SERIALIZABLE
};

enum class TransactionState
{
    OP_COMMITTED,
    ABORTED
};

inline std::string isolationLevelToString(const IsolationLevel &level);

class LSMEngine;
class TranManager;

class TranContext
{
    friend class TranManager;

public:

    TranContext(uint64_t trancId, std::shared_ptr<LSMEngine> engine,
                std::shared_ptr<TranManager> tranManager,
                const enum IsolationLevel &isolationLevel);

    void put(const std::string &key, const std::string &value);

    void remove(const std::string &key);

    std::optional<std::string> get(const std::string &key);

    // ! test_fail = true 是测试中手动触发的崩溃
    bool commit(bool testFail = false);

    bool abort();

    enum IsolationLevel getIsolationLevel();

public:

    std::shared_ptr<LSMEngine> m_engine;

    std::weak_ptr<TranManager> m_tranManager;

    uint64_t m_trancId;

    std::vector<Record> m_operations;

    std::unordered_map<std::string, std::string> m_tempMap;

    bool m_isCommited = false;

    bool m_isAborted = false;

    enum IsolationLevel m_isolationLevel;

private:

    std::unordered_map<std::string,
                       std::optional<std::pair<std::string, uint64_t>>>
        m_readMap;

    std::unordered_map<std::string,
                       std::optional<std::pair<std::string, uint64_t>>>
        m_rollbackMap;
};

class TranManager : public std::enable_shared_from_this<TranManager>
{

public:

    TranManager(std::string dataDir);

    ~TranManager();

    void initNewWal();

    void setEngine(std::shared_ptr<LSMEngine> engine);

    std::shared_ptr<TranContext> newTranc(const IsolationLevel &isolationLevel);

    uint64_t getNextTransactionId();

    uint64_t getMaxFlushedTrancId();

    uint64_t getCheckpointTrancId();

    std::set<uint64_t> &getFlushedTrancIds();

    void addReadyToFlushTrancId(uint64_t trancId, TransactionState state);

    void addFlushedTrancId(uint64_t trancId);
    // void remove_active_tranc_id(uint64_t tranc_id);

    bool writeToWal(const std::vector<Record> &records);

    std::map<uint64_t, std::vector<Record>> checkRecover();

    std::string getTrancIdFilePath();

    void writeTrancIdFile();

    void readTrancIdFile();
    // void flusher();

private:

    mutable std::mutex m_mutex;

    std::shared_ptr<LSMEngine> m_engine;

    std::shared_ptr<WAL> m_wal;

    std::string m_dataDir;

    // std::atomic<bool> flush_thread_running_ = true;
    std::atomic<uint64_t> m_nextTransactionId = 1;

    std::map<uint64_t, std::shared_ptr<TranContext>> m_activeTrans;

    std::map<uint64_t, TransactionState> m_readyToFlushTrancIds;

    std::set<uint64_t> m_flushedTrancIds;

    FileObj m_trancIdFile;
};

} // namespace tiny_lsm


#endif
