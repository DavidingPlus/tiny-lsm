#include "logger/logger.h"
#include "wal/record.h"
#include "lsm/engine.h"
#include "wal/wal.h"
#include <filesystem>
#include <gmock/gmock.h>
#include <gtest/gtest.h>


using namespace testing;
using namespace ::tiny_lsm;

class MockWAL : public WAL
{

public:

    MockWAL(const std::string &logPath, size_t bufferSize,
            uint64_t checkpointTrancId)
        : WAL(logPath, bufferSize, checkpointTrancId, 1, 100)
    {
    }

    MOCK_METHOD(void, cleaner, ());
    MOCK_METHOD(void, cleanWALFile, ());
    MOCK_METHOD(void, reset_file, ());

    FileObj *getLogFile() { return &m_logFile; }

    std::vector<Record> &getLogBuffer() { return m_logBuffer; }

    size_t getFileSizeLimit() { return m_fileSizeLimit; }

    void setCheckpointTrancId(uint64_t checkpointTrancId)
    {
        m_checkpointTrancId = checkpointTrancId;
    }

    uint64_t getCheckpointTrancId() { return m_checkpointTrancId; }
};

class WALTest : public ::testing::Test
{

protected:

    void SetUp() override
    {
        // 创建测试目录
        if (!std::filesystem::exists(m_testDir))
        {
            std::filesystem::create_directory(m_testDir);
        }
        else
        {
            // 清空测试目录
            for (const auto &entry : std::filesystem::directory_iterator(m_testDir))
            {
                std::filesystem::remove_all(entry.path());
            }
        }
    }

    void TearDown() override
    {
        // 清理测试文件
        if (std::filesystem::exists(m_testDir))
        {
            std::filesystem::remove_all(m_testDir);
        }
    }

    std::string m_testDir = "test_wal_dir";
};

TEST_F(WALTest, LogAndFlush)
{
    MockWAL wal(m_testDir, 10, 100);

    auto mockFile = wal.getLogFile();

    std::vector<Record> records1;
    std::vector<Record> records2;
    int record1Len = 8;
    int record2Len = 12;

    uint64_t trancId = 0;
    for (int i = 0; i < record1Len; i++)
    {
        auto trancStr = std::to_string(trancId);
        auto key = trancStr + "-key-" + std::to_string(i);
        if (i == 0)
        {
            auto rec = Record::createRecord(trancId);
            records1.push_back(rec);
        }
        else if (i == record1Len - 1)
        {
            auto rec = Record::commitRecord(trancId++);
            records1.push_back(rec);
        }
        else
        {
            auto value = trancStr + "-value-" + std::to_string(i);
            auto rec = Record::putRecord(trancId, key, value);
            records1.push_back(rec);
        }
    }

    for (int i = 0; i < record2Len; i++)
    {
        auto trancStr = std::to_string(trancId);
        auto key = trancStr + "-key-" + std::to_string(i);
        if (i == 0)
        {
            auto rec = Record::createRecord(trancId);
            records2.push_back(rec);
        }
        else if (i == record2Len - 1)
        {
            auto rec = Record::commitRecord(trancId++);
            records2.push_back(rec);
        }
        else
        {
            auto value = trancStr + "-value-" + std::to_string(i);
            auto rec = Record::putRecord(trancId, key, value);
            records2.push_back(rec);
        }
    }

    wal.log(records1, false);
    EXPECT_EQ(wal.getLogBuffer().size(), 8);

    wal.log(records2, false);
    EXPECT_EQ(wal.getLogBuffer().size(), 0);

    wal.flush();
    EXPECT_EQ(wal.getLogBuffer().size(), 0);
}

TEST_F(WALTest, RecoverTest)
{
    std::map<uint64_t, std::vector<Record>> expected;

    {
        MockWAL wal(m_testDir, 10, 100);

        std::vector<Record> records;
        int record1Len = 50;

        uint64_t trancId = 0;
        for (int i = 0; i < record1Len; i++)
        {
            auto trancStr = std::to_string(trancId);
            auto key = trancStr + "-key-" + std::to_string(i);
            if (i == 0)
            {
                auto rec = Record::createRecord(trancId);
                records.push_back(rec);
                expected[trancId].push_back(rec);
            }
            else if (i % 10 == 0 || i == record1Len - 1)
            {
                // 每10条记录或者最后一条记录提交一次
                auto rec = Record::commitRecord(trancId);
                records.push_back(rec);
                expected[trancId].push_back(rec);
                trancId++;
            }
            else
            {
                auto value = trancStr + "-value-" + std::to_string(i);
                auto rec = Record::putRecord(trancId, key, value);
                records.push_back(rec);
                expected[trancId].push_back(rec);
            }
            if (i % 20 == 0)
            {
                // 每20条记录写入一次
                wal.log(records);
                records.clear();
            }
        }
        if (!records.empty())
        {
            wal.log(records);
        }
    }

    // 恢复
    auto trancRecords = WAL::recover(m_testDir, 100);
    // 校验 Record
    uint64_t trancId = 0;
    for (auto &[trancId, records] : trancRecords)
    {
        EXPECT_EQ(records, expected[trancId]);
    }
}

TEST_F(WALTest, PartialFlushRecoveryTest)
{
    {
        LSM lsm(m_testDir);
        auto tranCtx1 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        auto tranCtx2 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        auto tranCtx3 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        auto tranCtx4 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);

        tranCtx4->put("key0", "value0");

        tranCtx2->put("key1", "value1");
        tranCtx2->put("key2", "value2");
        // 提交并刷新wal
        tranCtx2->commit();
        tranCtx4->commit();
        tranCtx1->put("key3", "value3");

        tranCtx3->put("key4", "value4");
        // 模拟写入到WAL后系统崩溃
        tranCtx1->commit(true);
    }
    {
        LSM lsm(m_testDir);
        EXPECT_EQ(lsm.get("key0").value(), "value0");
        EXPECT_EQ(lsm.get("key1").value(), "value1");
        EXPECT_EQ(lsm.get("key2").value(), "value2");
        EXPECT_EQ(lsm.get("key3").value(), "value3");
        EXPECT_FALSE(lsm.get("key4").has_value());
    }
}

TEST_F(WALTest, ConcurrentTransactionsTest)
{
    {
        LSM lsm(m_testDir);
        std::vector<std::thread> threads;
        auto globalCtx = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        for (int j = 0; j < 10; ++j)
        {
            globalCtx->put("key" + std::to_string(-1) + "-" + std::to_string(j),
                           "value" + std::to_string(j));
        }
        for (int i = 0; i < 40; ++i)
        {
            threads.emplace_back([&, i]()
                                 {
                                     auto ctx = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
                                     for (int j = 0; j < 1000; ++j)
                                     {
                                         ctx->put("key" + std::to_string(i) + "-" + std::to_string(j),
                                                  "value" + std::to_string(j));
                                     }
                                     ctx->commit();
                                 });
        }
        for (auto &t : threads) t.join();
        lsm.flushAll();
        for (int j = 10; j < 20; ++j)
        {
            globalCtx->put("key" + std::to_string(-1) + "-" + std::to_string(j),
                           "value" + std::to_string(j));
        }
        globalCtx->commit(true);
    }

    // 崩溃恢复后验证

    {
        LSM lsm(m_testDir);
        for (int i = 0; i < 40; ++i)
        {
            for (int j = 0; j < 100; ++j)
            {
                auto val = lsm.get("key" + std::to_string(i) + "-" + std::to_string(j));
                EXPECT_TRUE(val.has_value());
                EXPECT_EQ(val.value(), "value" + std::to_string(j));
            }
        }
        for (int j = 0; j < 20; ++j)
        {
            auto val = lsm.get("key" + std::to_string(-1) + "-" + std::to_string(j));
            EXPECT_TRUE(val.has_value());
            EXPECT_EQ(val.value(), "value" + std::to_string(j));
        }
    }
}

TEST_F(WALTest, HighConcurrencyWithAborts)
{
    // 测试高并发下混合提交和abort
    const int kThreadCount = 20;
    const int kOpsPerThread = 100;
    std::atomic<int> commitCount{0};
    std::atomic<int> abortCount{0};

    {
        LSM lsm(m_testDir);
        std::vector<std::thread> threads;

        for (int i = 0; i < kThreadCount; i++)
        {
            threads.emplace_back([&, i]
                                 {
                                     auto ctx = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
                                     bool doAbort = (i % 5 == 0); // 20%的事务abort

                                     for (int j = 0; j < kOpsPerThread; j++)
                                     {
                                         std::string key = "k" + std::to_string(i) + "_" + std::to_string(j);
                                         ctx->put(key, "v" + std::to_string(j));

                                         // 随机插入abort
                                         if (j == kOpsPerThread / 2 && doAbort)
                                         {
                                             ctx->abort();
                                             abortCount++;
                                             return;
                                         }
                                     }

                                     if (doAbort)
                                     {
                                         ctx->abort();
                                         abortCount++;
                                     }
                                     else
                                     {
                                         ctx->commit();
                                         commitCount++;
                                     }
                                 });
        }

        for (auto &t : threads) t.join();
    }

    // 恢复验证
    LSM recoveredLsm(m_testDir);
    int recoveredCount = 0;

    // 验证提交的事务存在，abort的事务不存在
    for (int i = 0; i < kThreadCount; i++)
    {
        bool shouldExist = (i % 5 != 0); // 非abort线程

        for (int j = 0; j < kOpsPerThread; j++)
        {
            std::string key = "k" + std::to_string(i) + "_" + std::to_string(j);
            auto result = recoveredLsm.get(key);

            if (shouldExist)
            {
                EXPECT_TRUE(result.has_value()) << "Missing key: " << key;
                EXPECT_EQ(result.value(), "v" + std::to_string(j));
                if (result.has_value()) recoveredCount++;
            }
            else
            {
                EXPECT_FALSE(result.has_value()) << "Aborted key present: " << key;
            }
        }
    }

    EXPECT_EQ(recoveredCount, commitCount * kOpsPerThread);
}

TEST_F(WALTest, MixedTransactionCommitAbortAndCrashRecovery)
{
    {
        LSM lsm(m_testDir);

        auto t1 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        t1->put("k1", "v1");
        t1->commit(); // 提交

        auto t2 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        t2->put("k2", "v2");
        t2->abort(); // 中止

        auto t3 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        // 未提交，也未中止
        t3->put("k3", "v3");

        auto t5 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        t5->put("k5", "v5");
        t5->commit();


        auto t6 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        t6->put("k6", "v6");
        t6->commit();

        auto t4 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        t4->put("k4", "v4");
        t4->commit();

        auto t7 = lsm.beginTran(IsolationLevel::READ_OP_COMMITTED);
        t7->put("k7", "v7");
        t7->commit();

        // 崩溃，t3未提交，t1、t4~t7已提交，t2已中止
    }

    // 模拟系统重启后的恢复
    LSM lsm(m_testDir);

    // t1、t4~t7 的数据应恢复
    EXPECT_EQ(lsm.get("k1").value(), "v1");
    EXPECT_EQ(lsm.get("k4").value(), "v4");
    EXPECT_EQ(lsm.get("k5").value(), "v5");
    EXPECT_EQ(lsm.get("k6").value(), "v6");
    EXPECT_EQ(lsm.get("k7").value(), "v7");

    // t2中止，t3未提交，应该被丢弃
    EXPECT_FALSE(lsm.get("k2").has_value());
    EXPECT_FALSE(lsm.get("k3").has_value());
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    return RUN_ALL_TESTS();
}
