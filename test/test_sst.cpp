#include "config/config.h"
#include "consts.h"
#include "logger/logger.h"
#include "sst/sst.h"
#include "sst/sst_iterator.h"
#include <filesystem>
#include <gtest/gtest.h>


using namespace ::tiny_lsm;

class SSTTest : public ::testing::Test
{

protected:

    void SetUp() override
    {
        // 创建测试目录
        if (!std::filesystem::exists("test_data"))
        {
            std::filesystem::create_directory("test_data");
        }
    }

    void TearDown() override
    {
        // 清理测试文件
        std::filesystem::remove_all("test_data");
    }

    // 辅助函数：创建一个包含有序数据的SST
    std::shared_ptr<SST> createTestSst(size_t blockSize, size_t numEntries)
    {
        SSTBuilder builder(blockSize, true);

        for (size_t i = 0; i < numEntries; i++)
        {
            std::string key = "key" + std::to_string(i);
            std::string value = "value" + std::to_string(i);
            builder.add(key, value, 0);
        }

        auto blockCache = std::make_shared<BlockCache>(
            TomlConfig::getInstance().getLsmBlockCacheCapacity(),
            TomlConfig::getInstance().getLsmBlockCacheK());

        return builder.build(1, "test_data/test.sst", blockCache);
    }
};

// 测试基本的写入和读取
TEST_F(SSTTest, BasicWriteAndRead)
{
    SSTBuilder builder(1024, true); // 1KB block size
    auto blockCache = std::make_shared<BlockCache>(
        TomlConfig::getInstance().getLsmBlockCacheCapacity(),
        TomlConfig::getInstance().getLsmBlockCacheK());

    // 添加一些数据
    builder.add("key1", "value1", 0);
    builder.add("key2", "value2", 0);
    builder.add("key3", "value3", 0);

    // 构建SST
    auto sst = builder.build(1, "test_data/basic.sst", blockCache);

    // 验证基本属性
    EXPECT_EQ(sst->getFirstKey(), "key1");
    EXPECT_EQ(sst->getLastKey(), "key3");
    EXPECT_EQ(sst->getSstId(), 1);
    EXPECT_GT(sst->sstSize(), 0);

    // 读取并验证数据
    auto block = sst->readBlock(0);
    EXPECT_TRUE(block != nullptr);
    auto value = block->getValueBinary("key2", 0);
    EXPECT_TRUE(value.has_value());
    EXPECT_EQ(*value, "value2");
}

// 测试block分裂
TEST_F(SSTTest, BlockSplitting)
{
    // 使用小的block size强制分裂
    SSTBuilder builder(64, true); // 很小的block size
    auto blockCache = std::make_shared<BlockCache>(
        TomlConfig::getInstance().getLsmBlockCacheCapacity(),
        TomlConfig::getInstance().getLsmBlockCacheK());

    // 添加足够多的数据以触发分裂
    for (int i = 0; i < 10; i++)
    {
        std::string key = "key" + std::to_string(i);
        std::string value = std::string(20, 'v') + std::to_string(i); // 较大的value
        builder.add(key, value, 0);
    }

    auto sst = builder.build(1, "test_data/split.sst", blockCache);

    // 验证有多个block
    EXPECT_GT(sst->numBlocks(), 1);

    // 验证每个block都可以正确读取
    for (size_t i = 0; i < sst->numBlocks(); i++)
    {
        auto block = sst->readBlock(i);
        EXPECT_TRUE(block != nullptr);
    }
}

// 测试key查找
TEST_F(SSTTest, KeySearch)
{
    auto sst = createTestSst(256, 100); // 创建包含100个entry的SST

    // 测试find_block_idx
    int64_t idx = sst->findBlockIdx("key50");
    auto block = sst->readBlock(idx);
    auto value = block->getValueBinary("key50", 0);
    EXPECT_TRUE(value.has_value());
    EXPECT_EQ(*value, "value50");

    // 测试边界情况
    EXPECT_EQ(sst->findBlockIdx("key999"), -1);
}

// 测试元数据
TEST_F(SSTTest, Metadata)
{
    auto sst = createTestSst(512, 10);

    // 验证block数量
    EXPECT_GT(sst->numBlocks(), 0);

    // 验证首尾key
    EXPECT_EQ(sst->getFirstKey(), "key0");
    EXPECT_EQ(sst->getLastKey(), "key9");
}

// 测试空SST构建
TEST_F(SSTTest, EmptySST)
{
    SSTBuilder builder(1024, true);
    auto blockCache = std::make_shared<BlockCache>(
        TomlConfig::getInstance().getLsmBlockCacheCapacity(),
        TomlConfig::getInstance().getLsmBlockCacheK());
    EXPECT_THROW(builder.build(1, "test_data/empty.sst", blockCache),
                 std::runtime_error);
}

// 测试SST重新打开
TEST_F(SSTTest, ReopenSST)
{
    // 首先创建一个SST
    auto sst = createTestSst(256, 10);
    auto blockCache = std::make_shared<BlockCache>(
        TomlConfig::getInstance().getLsmBlockCacheCapacity(),
        TomlConfig::getInstance().getLsmBlockCacheK());

    // 重新打开SST
    FileObj file = FileObj::open("test_data/test.sst", false);
    auto reopenedSst = SST::open(1, std::move(file), blockCache);

    // 验证数据一致性
    EXPECT_EQ(sst->getFirstKey(), reopenedSst->getFirstKey());
    EXPECT_EQ(sst->getLastKey(), reopenedSst->getLastKey());
    EXPECT_EQ(sst->numBlocks(), reopenedSst->numBlocks());
}

// 测试大文件
TEST_F(SSTTest, LargeSST)
{
    SSTBuilder builder(4096, true); // 4KB blocks
    auto blockCache = std::make_shared<BlockCache>(
        TomlConfig::getInstance().getLsmBlockCacheCapacity(),
        TomlConfig::getInstance().getLsmBlockCacheK());

    // 添加大量数据
    for (int i = 0; i < 1000; i++)
    {
        // key格式：key000, key001, ..., key999
        std::string key = "key" + std::string(3 - std::to_string(i).length(), '0') +
                          std::to_string(i);

        // value格式：val000, val001, ..., val999
        std::string value = "val" +
                            std::string(3 - std::to_string(i).length(), '0') +
                            std::to_string(i);

        builder.add(key, value, 0);
    }

    auto sst = builder.build(1, "test_data/large.sst", blockCache);

    // 验证数据完整性
    EXPECT_GT(sst->numBlocks(), 1);
    EXPECT_EQ(sst->getFirstKey(), "key000");
    EXPECT_EQ(sst->getLastKey(), "key999");

    // 随机访问一些key
    std::vector<int> testIndices = {0, 100, 500, 999};
    for (int i : testIndices)
    {
        std::string key = "key" + std::string(3 - std::to_string(i).length(), '0') +
                          std::to_string(i);
        int64_t idx = sst->findBlockIdx(key);
        auto block = sst->readBlock(idx);
        auto value = block->getValueBinary(key, 0);
        EXPECT_TRUE(value.has_value());

        // 构造期望的value
        std::string expectedValue =
            "val" + std::string(3 - std::to_string(i).length(), '0') +
            std::to_string(i);
        EXPECT_EQ(*value, expectedValue);
    }
}

TEST_F(SSTTest, LargeSSTPredicate)
{
    SSTBuilder builder(4096, true); // 4KB blocks
    auto blockCache = std::make_shared<BlockCache>(
        TomlConfig::getInstance().getLsmBlockCacheCapacity(),
        TomlConfig::getInstance().getLsmBlockCacheK());

    // 添加大量数据
    for (int i = 0; i < 1000; i++)
    {
        // key格式：key000, key001, ..., key999
        std::string key = "key" + std::string(3 - std::to_string(i).length(), '0') +
                          std::to_string(i);

        // value格式：val000, val001, ..., val999
        std::string value = "val" +
                            std::string(3 - std::to_string(i).length(), '0') +
                            std::to_string(i);

        builder.add(key, value, 0);
    }

    auto sst = builder.build(1, "test_data/large.sst", blockCache);

    auto result =
        sstItersMonotonyPredicate(sst, 0, [](const std::string &key)
                                  {
                                      if (key < "key300")
                                      {
                                          return 1;
                                          ;
                                      }
                                      if (key > "key500")
                                      {
                                          return -1;
                                          ;
                                      }
                                      return 0;
                                      // return key >= "key300" && key <= "key500";
                                  });
    EXPECT_TRUE(result.has_value());
    auto [iterBegin, iterEnd] = result.value();
    EXPECT_EQ(iterBegin.key(), "key300");
    for (int i = 0; i < 100; i++)
    {
        ++iterBegin;
    }
    EXPECT_EQ(iterBegin.key(), "key400");
    EXPECT_EQ(iterEnd.key(), "key501");
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    return RUN_ALL_TESTS();
}
