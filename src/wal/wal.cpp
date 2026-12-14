// src/wal/wal.cpp

#include "wal/wal.h"
#include "spdlog/spdlog.h"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

namespace tiny_lsm
{

// 从零开始的初始化流程
WAL::WAL(const std::string &logDir, size_t bufferSize,
         uint64_t checkpointTrancId, uint64_t cleanInterval,
         uint64_t fileSizeLimit)
    : m_bufferSize(bufferSize)
    , m_checkpointTrancId(checkpointTrancId)
    , m_stopCleaner(false)
    , m_cleanInterval(cleanInterval)
    , m_fileSizeLimit(fileSizeLimit)
{
    // TODO: Lab 5.4 实现WAL的初始化流程
    // ? 1. 设置 active_log_path_ = log_dir + "/wal.0"
    // ? 2. 用 FileObj::open(active_log_path_, true) 打开或创建 WAL 文件
    // ? 3. 启动清理线程: cleaner_thread_ = std::thread(&WAL::cleaner, this)
}

WAL::~WAL()
{
    // TODO: Lab 5.4 实现WAL的清理流程
    // ? 1. 强制将缓冲区所有内容刷盘: log({}, true)
    // ? 2. 加锁设置 stop_cleaner_ = true
    // ? 3. 等待清理线程结束: cleaner_thread_.join()
    // ? 4. 显式关闭文件: log_file_.close()
}

std::map<uint64_t, std::vector<Record>>
WAL::recover(const std::string &logDir, uint64_t checkpointTrancId)
{
    // TODO: Lab 5.5 检查需要重放的WAL日志
    // ? 1. 若 log_dir 不存在则直接返回空 map
    // ? 2. 遍历目录找到所有 "wal." 前缀的文件
    // ? 3. 按 seq 升序排序
    // ? 4. 逐文件读取所有 Record (Record::decode)
    // ?    仅保留 tranc_id > checkpoint_tranc_id 的记录
    // ? 5. 返回 map<tranc_id, records>
    return {};
}

// commit 时强制写入
void WAL::flush()
{
    // TODO: Lab 5.4 强制刷盘
    // ? 当前实现仅需加锁保证当前写入完成即可
    // ? 若 log() 中使用了缓冲区, 这里需要确保缓冲区内容全部落盘
    std::lock_guard<std::mutex> lock(m_mutex);
}

void WAL::setCheckpointTrancId(uint64_t checkpointTrancId)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_checkpointTrancId = checkpointTrancId;
}

void WAL::log(const std::vector<Record> &records, bool forceFlush)
{
    // TODO: Lab 5.4 实现WAL的写入流程
    // ? 1. 加锁
    // ? 2. 将 records 追加到 log_buffer_
    // ? 3. 若 log_buffer_.size() < buffer_size_ 且 !force_flush 则直接返回
    // ? 4. 否则将 log_buffer_ 中所有记录编码并写入 log_file_ (record.encode())
    // ? 5. 调用 log_file_.sync() 确保落盘
    // ? 6. 若文件大小超过 file_size_limit_ 则调用 reset_file() 滚动日志文件
}

void WAL::cleaner()
{
    // TODO: Lab 5.4 实现WAL的清理线程
    // ? 循环:
    // ?   1. sleep clean_interval_ 秒
    // ?   2. 若 stop_cleaner_ 为 true 则退出
    // ?   3. 调用 cleanWALFile() 清理已可以删除的旧 WAL 文件
}

void WAL::cleanWALFile()
{
    // 遍历log_file_所在的文件夹
    std::string dirPath;

    std::unique_lock<std::mutex> lock(m_mutex); // 只在获取当前文件路径时获取锁
    if (m_activeLogPath.find("/") != std::string::npos)
    {
        dirPath =
            m_activeLogPath.substr(0, m_activeLogPath.find_last_of("/")) + "/";
    }
    else
    {
        dirPath = "./";
    }
    lock.unlock();

    // wal文件格式为:
    // wal.seq

    std::vector<std::pair<size_t, std::string>> walPaths;

    for (const auto &entry : std::filesystem::directory_iterator(dirPath))
    {
        if (entry.is_regular_file() &&
            entry.path().filename().string().substr(0, 4) == "wal.")
        {
            std::string filename = entry.path().filename().string();
            size_t dotPos = filename.find_last_of(".");
            std::string seqStr = filename.substr(dotPos + 1);
            uint64_t seq = std::stoull(seqStr);
            walPaths.push_back({seq, entry.path().string()});
        }
    }

    // 按照seq升序排序
    std::sort(walPaths.begin(), walPaths.end(),
              [](const std::pair<size_t, std::string> &a,
                 const std::pair<size_t, std::string> &b)
              {
                  return a.first < b.first;
              });

    // 判断是否可以删除
    std::vector<FileObj> delPaths;
    for (int idx = 0; idx < (int)walPaths.size() - 1; idx++)
    {
        auto curPath = walPaths[idx].second;
        auto curFile = FileObj::open(curPath, false);
        // 遍历文件记录, 读取所有的tranc_id,
        // 判断是否都小于等于checkpoint_tranc_id_
        size_t offset = 0;
        bool hasUnfinished = false;
        while (offset + sizeof(uint16_t) < curFile.size())
        {
            uint16_t recordSize = curFile.readUint16(offset);
            uint64_t trancId = curFile.readUint64(offset + sizeof(uint16_t));
            if (trancId > m_checkpointTrancId)
            {
                hasUnfinished = true;
                break;
            }
            offset += recordSize;
        }
        if (!hasUnfinished)
        {
            delPaths.push_back(std::move(curFile));
        }
    }

    for (auto &delFile : delPaths)
    {
        delFile.delFile();
    }
}

void WAL::reset_file()
{
    // wal文件格式为:
    // wal.seq
    // 当当前wal文件容量超出阈值后, 创建新的文件, 将seq自增

    auto oldPath = m_activeLogPath;
    // 字符串处理获取seq
    auto seq = std::stoi(oldPath.substr(oldPath.find_last_of(".") + 1));
    seq++;

    m_activeLogPath = oldPath.substr(0, oldPath.find_last_of(".")) + "." +
                      std::to_string(seq);

    // 创建新的文件
    m_logFile = FileObj::createAndWrite(m_activeLogPath, {});
}
} // namespace tiny_lsm
