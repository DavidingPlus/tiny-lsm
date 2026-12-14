// include/wal/wal.h

#ifndef _TINY_LSM_WAL_WAL_H_INCLUDED_
#define _TINY_LSM_WAL_WAL_H_INCLUDED_

#include "utils/files.h"
#include "record.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tiny_lsm
{

class WAL
{

public:

    WAL(const std::string &logDir, size_t bufferSize,
        uint64_t checkpointTrancId, uint64_t cleanInterval,
        uint64_t fileSizeLimit);

    ~WAL();

    static std::map<uint64_t, std::vector<Record>>
    recover(const std::string &logDir, uint64_t checkpointTrancId);

    // 将记录添加到缓冲区
    void log(const std::vector<Record> &records, bool forceFlush = false);

    // 强制将缓冲区中的数据写入 WAL 文件
    void flush();

    void setCheckpointTrancId(uint64_t checkpointTrancId);

private:

    void cleaner();

    void cleanWALFile();

    void reset_file();

protected:

    std::string m_activeLogPath;

    FileObj m_logFile;

    size_t m_fileSizeLimit;

    std::mutex m_mutex;

    std::vector<Record> m_logBuffer;

    size_t m_bufferSize;

    std::thread m_cleanerThread;

    uint64_t m_checkpointTrancId;

    std::atomic<bool> m_stopCleaner;

    uint64_t m_cleanInterval;
};
} // namespace tiny_lsm


#endif
