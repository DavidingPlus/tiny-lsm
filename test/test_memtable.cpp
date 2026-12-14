#include "consts.h"
#include "iterator/iterator.h"
#include "logger/logger.h"
#include "memtable/memtable.h"
#include <gtest/gtest.h>
#include <iomanip>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <chrono>


using namespace ::tiny_lsm;

// 测试基本的插入和查询操作
TEST(MemTableTest, BasicOperations)
{
    MemTable memtable;

    // 测试插入和查找
    memtable.put("key1", "value1", 0);
    EXPECT_EQ(memtable.get("key1", 0).getValue(), "value1");

    // 测试更新
    memtable.put("key1", "new_value", 0);
    EXPECT_EQ(memtable.get("key1", 0).getValue(), "new_value");

    // 测试不存在的key
    EXPECT_FALSE(memtable.get("nonexistent", 0).isValid());
}

// 测试删除操作
TEST(MemTableTest, RemoveOperations)
{
    MemTable memtable;

    // 插入并删除
    memtable.put("key1", "value1", 0);
    memtable.remove("key1", 0);
    EXPECT_TRUE(memtable.get("key1", 0).getValue().empty());

    // 删除不存在的key
    memtable.remove("nonexistent", 0);
    EXPECT_TRUE(memtable.get("nonexistent", 0).getValue().empty());
}

// 测试冻结表操作
TEST(MemTableTest, FrozenTableOperations)
{
    MemTable memtable;

    // 在当前表中插入数据
    memtable.put("key1", "value1", 0);
    memtable.put("key2", "value2", 0);

    // 冻结当前表
    memtable.frozenCurTable();

    // 在新的当前表中插入数据
    memtable.put("key3", "value3", 0);

    // 验证所有数据都能被访问到
    EXPECT_EQ(memtable.get("key1", 0).getValue(), "value1");
    EXPECT_EQ(memtable.get("key2", 0).getValue(), "value2");
    EXPECT_EQ(memtable.get("key3", 0).getValue(), "value3");
}

// 测试大量数据操作
TEST(MemTableTest, LargeScaleOperations)
{
    MemTable memtable;
    const int kNumEntries = 1000;

    // 插入大量数据
    for (int i = 0; i < kNumEntries; i++)
    {
        std::string key = "key" + std::to_string(i);
        std::string value = "value" + std::to_string(i);
        memtable.put(key, value, 0);
    }

    // 验证数据
    for (int i = 0; i < kNumEntries; i++)
    {
        std::string key = "key" + std::to_string(i);
        std::string expected = "value" + std::to_string(i);
        EXPECT_EQ(memtable.get(key, 0).getValue(), expected);
    }
}

// 测试内存大小跟踪
TEST(MemTableTest, MemorySizeTracking)
{
    MemTable memtable;

    // 初始大小应该为0
    EXPECT_EQ(memtable.getTotalSize(), 0);

    // 添加数据后大小应该增加
    memtable.put("key1", "value1", 0);
    EXPECT_GT(memtable.getCurSize(), 0);

    // 冻结表后，frozen_size应该增加
    size_t sizeBeforeFreeze = memtable.getTotalSize();
    memtable.frozenCurTable();
    EXPECT_EQ(memtable.getFrozenSize(), sizeBeforeFreeze);
}

// 测试多次冻结表操作
TEST(MemTableTest, MultipleFrozenTables)
{
    MemTable memtable;

    // 第一次冻结
    memtable.put("key1", "value1", 0);
    memtable.frozenCurTable();

    // 第二次冻结
    memtable.put("key2", "value2", 0);
    memtable.frozenCurTable();

    // 在当前表中添加数据
    memtable.put("key3", "value3", 0);

    // 验证所有数据都能访问
    EXPECT_EQ(memtable.get("key1", 0).getValue(), "value1");
    EXPECT_EQ(memtable.get("key2", 0).getValue(), "value2");
    EXPECT_EQ(memtable.get("key3", 0).getValue(), "value3");
}

// 测试迭代器在复杂操作序列下的行为
TEST(MemTableTest, IteratorComplexOperations)
{
    MemTable memtable;

    // 第一批操作：基本插入
    memtable.put("key1", "value1", 0);
    memtable.put("key2", "value2", 0);
    memtable.put("key3", "value3", 0);

    // 验证第一批操作
    std::vector<std::pair<std::string, std::string>> result1;
    for (auto it = memtable.begin(0); it != memtable.end(); ++it)
    {
        result1.push_back(*it);
    }
    ASSERT_EQ(result1.size(), 3);
    EXPECT_EQ(result1[0].first, "key1");
    EXPECT_EQ(result1[0].second, "value1");
    EXPECT_EQ(result1[2].second, "value3");

    // 冻结当前表
    memtable.frozenCurTable();

    // 第二批操作：更新和删除
    memtable.put("key2", "value2_updated", 0); // 更新已存在的key
    memtable.remove("key1", 0);                // 删除一个key
    memtable.put("key4", "value4", 0);         // 插入新key

    // 验证第二批操作
    std::vector<std::pair<std::string, std::string>> result2;
    for (auto it = memtable.begin(0); it != memtable.end(); ++it)
    {
        result2.push_back(*it);
    }
    ASSERT_EQ(result2.size(), 3); // key1被删除，key4被添加
    EXPECT_EQ(result2[0].first, "key2");
    EXPECT_EQ(result2[0].second, "value2_updated");
    EXPECT_EQ(result2[2].first, "key4");

    // 再次冻结当前表
    memtable.frozenCurTable();

    // 第三批操作：混合操作
    memtable.put("key1", "value1_new", 0);   // 重新插入被删除的key
    memtable.remove("key3", 0);              // 删除一个在第一个frozen table中的key
    memtable.put("key2", "value2_final", 0); // 再次更新key2
    memtable.put("key5", "value5", 0);       // 插入新key

    // 验证最终结果
    std::vector<std::pair<std::string, std::string>> finalResult;
    for (auto it = memtable.begin(0); it != memtable.end(); ++it)
    {
        finalResult.push_back(*it);
    }

    // 验证最终状态
    ASSERT_EQ(finalResult.size(), 4); // key1, key2, key4, key5

    // 验证具体内容
    EXPECT_EQ(finalResult[0].first, "key1");
    EXPECT_EQ(finalResult[0].second, "value1_new");

    EXPECT_EQ(finalResult[1].first, "key2");
    EXPECT_EQ(finalResult[1].second, "value2_final");

    EXPECT_EQ(finalResult[2].first, "key4");
    EXPECT_EQ(finalResult[2].second, "value4");

    EXPECT_EQ(finalResult[3].first, "key5");
    EXPECT_EQ(finalResult[3].second, "value5");

    // 验证被删除的key确实不存在
    bool hasKey3 = false;
    auto res = memtable.get("key3", 0);
    EXPECT_TRUE(res.getValue().empty());
}

TEST(MemTableTest, ConcurrentOperations)
{
    MemTable memtable;
    const int kNumReaders = 4;       // 读线程数
    const int kNumWriters = 2;       // 写线程数
    const int kNumOperations = 1000; // 每个线程的操作数

    // 用于同步所有线程的开始
    std::atomic<bool> start{false};
    // 用于等待所有线程完成
    std::atomic<int> completionCounter{kNumReaders + kNumWriters +
                                       1}; // +1 for freeze thread

    // 记录写入的键，用于验证
    std::vector<std::string> insertedKeys;
    std::mutex keysMutex;

    // 写线程函数
    auto writerFunc = [&](int threadId)
    {
        while (!start)
        {
            std::this_thread::yield();
        }

        for (int i = 0; i < kNumOperations; ++i)
        {
            std::string key =
                "key_" + std::to_string(threadId) + "_" + std::to_string(i);
            std::string value =
                "value_" + std::to_string(threadId) + "_" + std::to_string(i);

            if (i % 3 == 0)
            {
                // 插入操作
                memtable.put(key, value, 0);
                {
                    std::lock_guard<std::mutex> lock(keysMutex);
                    insertedKeys.push_back(key);
                }
            }
            else if (i % 3 == 1)
            {
                // 删除操作
                memtable.remove(key, 0);
            }
            else
            {
                // 更新操作
                memtable.put(key, value + "_updated", 0);
            }

            std::this_thread::sleep_for(std::chrono::microseconds(rand() % 100));
        }

        completionCounter--;
    };

    // 读线程函数
    auto readerFunc = [&](int threadId)
    {
        while (!start)
        {
            std::this_thread::yield();
        }

        int foundCount = 0;
        for (int i = 0; i < kNumOperations; ++i)
        {
            // 随机选择一个已插入的key进行查询
            std::string keyToFind;
            {
                std::lock_guard<std::mutex> lock(keysMutex);
                if (!insertedKeys.empty())
                {
                    keyToFind = insertedKeys[rand() % insertedKeys.size()];
                }
            }

            if (!keyToFind.empty())
            {
                auto result = memtable.get(keyToFind, 0);
                if (result.isValid())
                {
                    foundCount++;
                }
            }

            // 每隔一段时间进行一次遍历操作
            if (i % 100 == 0)
            {
                std::vector<std::pair<std::string, std::string>> items;
                for (auto it = memtable.begin(0); it != memtable.end(); ++it)
                {
                    items.push_back(*it);
                }
            }

            std::this_thread::sleep_for(std::chrono::microseconds(rand() % 50));
        }

        completionCounter--;
    };

    // 冻结线程函数
    auto freezeFunc = [&]()
    {
        while (!start)
        {
            std::this_thread::yield();
        }

        // 定期执行冻结操作
        for (int i = 0; i < 5; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            memtable.frozenCurTable();

            // 验证冻结后的表
            size_t frozenSize = memtable.getFrozenSize();
            EXPECT_GE(frozenSize, 0);

            // 验证总大小
            size_t totalSize = memtable.getTotalSize();
            EXPECT_GE(totalSize, frozenSize);
        }

        completionCounter--;
    };

    // 创建并启动写线程
    std::vector<std::thread> writers;
    for (int i = 0; i < kNumWriters; ++i)
    {
        writers.emplace_back(writerFunc, i);
    }

    // 创建并启动读线程
    std::vector<std::thread> readers;
    for (int i = 0; i < kNumReaders; ++i)
    {
        readers.emplace_back(readerFunc, i);
    }

    // 创建并启动冻结线程
    std::thread freezeThread(freezeFunc);

    // 给线程一点时间进入等待状态
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 记录开始时间
    auto startTime = std::chrono::high_resolution_clock::now();

    // 发送开始信号
    start = true;

    // 等待所有线程完成
    while (completionCounter > 0)
    {
        std::this_thread::yield();
    }

    // 记录结束时间
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        endTime - startTime);

    // 等待所有线程结束
    for (auto &w : writers)
    {
        w.join();
    }
    for (auto &r : readers)
    {
        r.join();
    }
    freezeThread.join();

    // 验证最终状态
    size_t finalSize = 0;
    for (auto it = memtable.begin(0); it != memtable.end(); ++it)
    {
        finalSize++;
    }

    // 输出统计信息
    // std::cout << "Concurrent test completed in " << duration.count()
    //           << "ms\nFinal memtable size: " << final_size
    //           << "\nTotal size: " << memtable.get_total_size()
    //           << "\nFrozen size: " << memtable.get_frozen_size() << std::endl;

    // 基本正确性检查
    EXPECT_GT(memtable.getTotalSize(), 0);              // 总大小应该大于0
    EXPECT_LE(finalSize, kNumWriters * kNumOperations); // 大小不应超过最大可能值
}

TEST(MemTableTest, PreffixIter)
{
    MemTable memtable;

    // 在当前表中插入数据
    memtable.put("abc", "3", 0);
    memtable.put("abcde", "5", 0);
    memtable.put("abcd", "4", 0);
    memtable.put("xxx", "-1", 0);
    memtable.put("abcdef", "6", 0);
    memtable.put("yyyy", "-1", 0);

    // 冻结当前表
    memtable.frozenCurTable();

    // 在新的当前表中插入数据
    memtable.put("zz", "-1", 0);
    memtable.put("abcdefg", "7", 0);
    memtable.remove("abcd", 0);
    memtable.put("abcdefgh", "8", 0);
    memtable.put("ab", "2", 0);
    memtable.put("wwwwww", "-1", 0);

    // 冻结当前表
    memtable.frozenCurTable();

    // 在新的当前表中插入数据
    memtable.put("mmmmm", "-1", 0);
    memtable.remove("ab", 0);
    memtable.put("abc", "33", 0);

    int id = 0;
    std::vector<std::pair<std::string, std::string>> answer{{"abc", "33"},
                                                            {"abcde", "5"},
                                                            {"abcdef", "6"},
                                                            {"abcdefg", "7"},
                                                            {"abcdefgh", "8"}};

    for (auto it = memtable.itersPreffix("ab", 0); !it.isEnd(); ++it)
    {
        EXPECT_EQ(it->first, answer[id].first);
        EXPECT_EQ(it->second, answer[id].second);
        id++;
    }
}

TEST(MemTableTest, ItersPredicate_Base)
{
    MemTable memtable;
    memtable.put("prefix1", "value1", 0);
    memtable.put("prefix2", "value2", 0);
    memtable.put("prefix3", "value3", 0);
    memtable.put("other", "value4", 0);
    memtable.put("longerkey", "value5", 0);
    memtable.put("averylongkey", "value6", 0);
    memtable.put("medium", "value7", 0);
    memtable.put("midway", "value8", 0);
    memtable.put("midpoint", "value9", 0);

    // 测试前缀匹配
    auto prefixResult =
        memtable.itersMonotonyPredicate(0, [](const std::string &key)
                                        {
                                            auto matchStr = key.substr(0, 3);
                                            if (matchStr == "pre")
                                            {
                                                return 0;
                                            }
                                            else if (matchStr < "pre")
                                            {
                                                return 1;
                                            }
                                            return -1;
                                        });
    ASSERT_TRUE(prefixResult.has_value());
    auto [prefixBeginIter, prefixEndIter] = prefixResult.value();
    EXPECT_EQ(prefixBeginIter->first, "prefix1");
    EXPECT_TRUE(prefixEndIter.isEnd());

    EXPECT_EQ(prefixBeginIter->second, "value1");
    ++prefixBeginIter;
    EXPECT_EQ(prefixBeginIter->second, "value2");
    ++prefixBeginIter;
    EXPECT_EQ(prefixBeginIter->second, "value3");

    // 测试范围匹配
    auto range = std::make_pair("l", "n"); // [l, n)
    auto rangeResult =
        memtable.itersMonotonyPredicate(0, [&range](const std::string &key)
                                        {
                                            if (key < range.first)
                                            {
                                                return 1;
                                            }
                                            else if (key >= range.second)
                                            {
                                                return -1;
                                            }
                                            else
                                            {
                                                return 0;
                                            }
                                        });
    ASSERT_TRUE(rangeResult.has_value());
    auto [rangeBeginIter, rangeEndIter] = rangeResult.value();
    EXPECT_EQ(rangeBeginIter->first, "longerkey");
    ++rangeBeginIter;
    EXPECT_EQ(rangeBeginIter->first, "medium");
    ++rangeBeginIter;
    EXPECT_EQ(rangeBeginIter->first, "midpoint");
    ++rangeBeginIter;
    EXPECT_EQ(rangeBeginIter->first, "midway");
    ++rangeBeginIter;
    EXPECT_TRUE(rangeBeginIter.isEnd());
}

TEST(MemTableTest, ItersPredicate_Large)
{
    MemTable memtable;
    int num = 10000;

    for (int i = 0; i < num; ++i)
    {
        std::ostringstream ossKey;
        std::ostringstream ossValue;

        // 设置数字为4位长度，不足的部分用前导零填充
        ossKey << "key" << std::setw(4) << std::setfill('0') << i;
        ossValue << "value" << std::setw(4) << std::setfill('0') << i;

        std::string key = ossKey.str();
        std::string value = ossValue.str();

        memtable.put(key, value, 0);
    }

    memtable.remove("key1015", 0);

    auto result =
        memtable.itersMonotonyPredicate(0, [](const std::string &key)
                                        {
                                            if (key < "key1010")
                                            {
                                                return 1;
                                            }
                                            else if (key >= "key1020")
                                            {
                                                return -1;
                                            }
                                            else
                                            {
                                                return 0;
                                            }
                                        });

    ASSERT_TRUE(result.has_value());
    auto [rangeBeginIter, rangeEndIter] = result.value();
    EXPECT_EQ(rangeBeginIter->first, "key1010");
    for (int i = 0; i < 5; i++)
    {
        ++rangeBeginIter;
    }
    EXPECT_EQ(rangeBeginIter->first, "key1016");
    for (int i = 0; i < 5; i++)
    {
        ++rangeBeginIter;
    }
    EXPECT_TRUE(rangeBeginIter.isEnd());
}

int main(int argc, char **argv)
{
    testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    // reset_log_level("trace"); // ! 慎用, 日志输出量非常大
    return RUN_ALL_TESTS();
}
