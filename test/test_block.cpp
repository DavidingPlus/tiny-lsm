#include "block/block.h"
#include "block/block_iterator.h"
#include "config/config.h"
#include "logger/logger.h"
#include <gtest/gtest.h>
#include <iomanip>
#include <memory>
#include <vector>


using namespace ::tiny_lsm;

class BlockTest : public ::testing::Test
{

protected:

    // 预定义的编码数据
    std::vector<uint8_t> getEncodedBlock()
    {
        /*
    Block layout (3 entries):
    Entry1: key="apple", value="red"
    Entry2: key="banana", value="yellow"
    Entry3: key="orange", value="orange"
    */
        std::vector<uint8_t> encoded = {
            // Data Section
            // Entry 1: "apple" -> "red"
            5, 0,                    // key_len = 5
            'a', 'p', 'p', 'l', 'e', // key
            3, 0,                    // value_len = 3
            'r', 'e', 'd',           // value
            1, 0, 0, 0, 0, 0, 0, 0,  // tranc_id = 1

            // Entry 2: "banana" -> "yellow"
            6, 0,                         // key_len = 6
            'b', 'a', 'n', 'a', 'n', 'a', // key
            6, 0,                         // value_len = 6
            'y', 'e', 'l', 'l', 'o', 'w', // value
            2, 0, 0, 0, 0, 0, 0, 0,       // tranc_id = 2

            // Entry 3: "orange" -> "orange3"
            6, 0,                              // key_len = 6
            'o', 'r', 'a', 'n', 'g', 'e',      // key
            7, 0,                              // value_len = 6
            'o', 'r', 'a', 'n', 'g', 'e', '3', // value
            3, 0, 0, 0, 0, 0, 0, 0,            // tranc_id = 3

            // Entry 4: "orange" -> "orange2"
            6, 0,                              // key_len = 6
            'o', 'r', 'a', 'n', 'g', 'e',      // key
            7, 0,                              // value_len = 6
            'o', 'r', 'a', 'n', 'g', 'e', '2', // value
            2, 0, 0, 0, 0, 0, 0, 0,            // tranc_id = 2

            // Entry 5: "orange" -> "orange1"
            6, 0,                              // key_len = 6
            'o', 'r', 'a', 'n', 'g', 'e',      // key
            7, 0,                              // value_len = 6
            'o', 'r', 'a', 'n', 'g', 'e', '1', // value
            1, 0, 0, 0, 0, 0, 0, 0,            // tranc_id = 1

            // Offset Section (每个entry的起始位置)
            0, 0,  // offset[0] = 0
            20, 0, // offset[1] = 12 (第二个entry的起始位置)
            44, 0, // offset[2] = 24 (第三个entry的起始位置)
            69, 0, // offset[3] = 36 (第四个entry的起始位置)
            94, 0, // offset[4] = 48 (第五个entry的起始位置)

            // Num of elements
            5, 0 // num_elements = 5
        };
        return encoded;
    }
};

// 测试解码
TEST_F(BlockTest, DecodeTest)
{
    auto encoded = getEncodedBlock();
    auto block = Block::decode(encoded, false);

    // 验证第一个key
    EXPECT_EQ(block->getFirstKey(), "apple");

    // 验证所有key-value对
    EXPECT_EQ(block->getValueBinary("apple", 0).value(), "red");
    EXPECT_EQ(block->getValueBinary("banana", 0).value(), "yellow");
    EXPECT_EQ(block->getValueBinary("orange", 0).value(), "orange3");

    // 指定事务id查询
    EXPECT_EQ(block->getValueBinary("orange", 1).value(), "orange1");
    EXPECT_EQ(block->getValueBinary("orange", 2).value(), "orange2");
    EXPECT_EQ(block->getValueBinary("orange", 3).value(), "orange3");
}

// 测试编码
TEST_F(BlockTest, EncodeTest)
{
    Block block(1024);
    block.addEntry("apple", "red", 1, false);
    block.addEntry("banana", "yellow", 2, false);
    block.addEntry("orange", "orange3", 3, false);
    block.addEntry("orange", "orange2", 2, false);
    block.addEntry("orange", "orange1", 1, false);

    auto encoded = block.encode();

    // 解码并验证
    auto decoded = Block::decode(encoded);
    EXPECT_EQ(decoded->getValueBinary("apple", 1).value(), "red");
    EXPECT_EQ(decoded->getValueBinary("banana", 2).value(), "yellow");
    EXPECT_EQ(decoded->getValueBinary("orange", 0).value(), "orange3");

    // 指定事务id查询
    EXPECT_EQ(decoded->getValueBinary("orange", 1).value(), "orange1");
    EXPECT_EQ(decoded->getValueBinary("orange", 2).value(), "orange2");
    EXPECT_EQ(decoded->getValueBinary("orange", 3).value(), "orange3");
}

// 测试二分查找
TEST_F(BlockTest, BinarySearchTest)
{
    Block block(1024);
    block.addEntry("apple", "red", 0, false);
    block.addEntry("banana", "yellow", 0, false);
    block.addEntry("orange", "orange", 0, false);

    // 测试存在的key
    EXPECT_EQ(block.getValueBinary("apple", 0).value(), "red");
    EXPECT_EQ(block.getValueBinary("banana", 0).value(), "yellow");
    EXPECT_EQ(block.getValueBinary("orange", 0).value(), "orange");

    // 测试不存在的key
    EXPECT_FALSE(block.getValueBinary("grape", 0).has_value());
    EXPECT_FALSE(block.getValueBinary("", 0).has_value());
}

// 测试边界情况
TEST_F(BlockTest, EdgeCasesTest)
{
    Block block(1024);

    // 空block
    EXPECT_EQ(block.getFirstKey(), "");
    EXPECT_FALSE(block.getValueBinary("any", 0).has_value());

    // 添加空key和value
    block.addEntry("", "", 0, false);
    EXPECT_EQ(block.getFirstKey(), "");
    EXPECT_EQ(block.getValueBinary("", 0).value(), "");

    // 添加包含特殊字符的key和value
    block.addEntry("key\0with\tnull", "value\rwith\nnull", 0, false);
    std::string specialKey("key\0with\tnull");
    std::string specialValue("value\rwith\nnull");
    EXPECT_EQ(block.getValueBinary(specialKey, 0).value(), specialValue);
}

// 测试大数据量
TEST_F(BlockTest, LargeDataTest)
{
    Block block(1024 * 32);
    const int kN = 1000;

    // 添加大量数据
    for (int i = 0; i < kN; i++)
    {
        // 使用 std::format 或 sprintf 进行补零
        char keyBuf[16];
        snprintf(keyBuf, sizeof(keyBuf), "key%03d", i); // 补零到3位
        std::string key = keyBuf;

        char valueBuf[16];
        snprintf(valueBuf, sizeof(valueBuf), "value%03d", i);
        std::string value = valueBuf;

        block.addEntry(key, value, 0, false);
    }

    // 验证所有数据
    for (int i = 0; i < kN; i++)
    {
        char keyBuf[16];
        snprintf(keyBuf, sizeof(keyBuf), "key%03d", i);
        std::string key = keyBuf;

        char valueBuf[16];
        snprintf(valueBuf, sizeof(valueBuf), "value%03d", i);
        std::string expectedValue = valueBuf;

        EXPECT_EQ(block.getValueBinary(key, 0).value(), expectedValue);
    }
}

// 测试错误处理
TEST_F(BlockTest, ErrorHandlingTest)
{
    // 测试解码无效数据
    std::vector<uint8_t> invalidData = {1}; // 太短
    EXPECT_THROW(Block::decode(invalidData), std::runtime_error);

    // 测试空vector
    std::vector<uint8_t> emptyData;
    EXPECT_THROW(Block::decode(emptyData), std::runtime_error);
}

// 测试迭代器
TEST_F(BlockTest, IteratorTest)
{
    // 使用 make_shared 创建 Block
    auto block = std::make_shared<Block>(4096);

    // 1. 测试空block的迭代器
    EXPECT_EQ(block->begin(), block->end());

    // 2. 添加有序数据
    const int kN = 100;
    std::vector<std::pair<std::string, std::string>> testData;

    for (int i = 0; i < kN; i++)
    {
        char keyBuf[16], valueBuf[16];
        snprintf(keyBuf, sizeof(keyBuf), "key%03d", i);
        snprintf(valueBuf, sizeof(valueBuf), "value%03d", i);

        block->addEntry(keyBuf, valueBuf, 0, false);
        testData.emplace_back(keyBuf, valueBuf);
    }

    // 3. 测试正向遍历和数据正确性
    size_t count = 0;
    for (const auto &[key, value] : *block)
    { // 注意这里使用 *block
        EXPECT_EQ(key, testData[count].first);
        EXPECT_EQ(value, testData[count].second);
        count++;
    }
    EXPECT_EQ(count, testData.size());

    // 4. 测试迭代器的比较和移动
    auto it = block->begin();
    EXPECT_EQ(it->first, "key000");
    ++it;
    EXPECT_EQ(it->first, "key001");
    ++it;
    EXPECT_EQ(it->first, "key002");

    // 5. 测试编码后的迭代
    auto encoded = block->encode();
    auto decodedBlock = Block::decode(encoded);
    count = 0;
    for (auto it = decodedBlock->begin(); it != decodedBlock->end(); ++it)
    {
        EXPECT_EQ(it->first, testData[count].first);
        EXPECT_EQ(it->second, testData[count].second);
        count++;
    }
}

// 包含多个事务操作的key的迭代器
TEST_F(BlockTest, TrancIteratorTest)
{
    auto block = std::make_shared<Block>(4096);

    // 添加多个事务操作的key
    block->addEntry("key1", "value1", 1, false);

    block->addEntry("key2", "value222", 3, false);
    block->addEntry("key2", "value22", 2, false);
    block->addEntry("key2", "value2", 1, false);

    block->addEntry("key3", "value3", 1, false);
    block->addEntry("key4", "value4", 2, false);
    block->addEntry("key5", "value5", 3, false);

    std::vector<std::pair<std::string, std::string>> expectedData = {
        {"key1", "value1"},
        {"key2", "value222"},
        {"key3", "value3"},
        {"key4", "value4"},
        {"key5", "value5"}};

    std::vector<std::pair<std::string, std::string>> results;

    for (auto it = block->begin(); it != block->end(); ++it)
    {
        results.emplace_back(it->first, it->second);
    }

    EXPECT_EQ(results, expectedData);
}

TEST_F(BlockTest, PredicateTest)
{
    std::vector<uint8_t> encodedP;
    {
        std::shared_ptr<Block> block1 =
            std::make_shared<Block>(TomlConfig::getInstance().getLsmBlockSize());
        int num = 50;

        for (int i = 0; i < num; ++i)
        {
            std::ostringstream ossKey;
            std::ostringstream ossValue;

            // 设置数字为4位长度，不足的部分用前导零填充
            ossKey << "key" << std::setw(4) << std::setfill('0') << i;
            ossValue << "value" << std::setw(4) << std::setfill('0') << i;

            std::string key = ossKey.str();
            std::string value = ossValue.str();

            block1->addEntry(key, value, 0, false);
        }

        auto result =
            block1->getMonotonyPredicateIters(0, [](const std::string &key)
                                              {
                                                  if (key < "key0020")
                                                  {
                                                      return 1;
                                                  }
                                                  if (key >= "key0030")
                                                  {
                                                      return -1;
                                                  }
                                                  return 0;
                                              });
        EXPECT_TRUE(result.has_value());
        auto [itBegin, itEnd] = result.value();
        EXPECT_EQ((*itBegin)->first, "key0020");
        EXPECT_EQ((*itEnd)->first, "key0030");
        for (int i = 0; i < 5; i++)
        {
            ++(*itBegin);
        }
        EXPECT_EQ((*itBegin)->first, "key0025");

        encodedP = block1->encode();
    }
    std::shared_ptr<Block> block2 = Block::decode(encodedP);

    auto result =
        block2->getMonotonyPredicateIters(0, [](const std::string &key)
                                          {
                                              if (key < "key0020")
                                              {
                                                  return 1;
                                              }
                                              if (key >= "key0030")
                                              {
                                                  return -1;
                                              }
                                              return 0;
                                          });
    EXPECT_TRUE(result.has_value());
    auto [itBegin, itEnd] = result.value();
    EXPECT_EQ((*itBegin)->first, "key0020");
    EXPECT_EQ((*itEnd)->first, "key0030");
    for (int i = 0; i < 5; i++)
    {
        ++(*itBegin);
    }
    EXPECT_EQ((*itBegin)->first, "key0025");
}

// 包含了事务的谓词迭代器
TEST_F(BlockTest, TrancPredicateTest)
{
    std::vector<uint8_t> encodedP;

    {
        std::shared_ptr<Block> block1 =
            std::make_shared<Block>(TomlConfig::getInstance().getLsmBlockSize());
        int num = 50;

        block1->addEntry("key0", "value0", 0, false);
        block1->addEntry("key1", "value1", 1, false);
        block1->addEntry("key2", "value22", 10, false);
        block1->addEntry("key2", "value2", 2, false);
        block1->addEntry("key3", "value3", 3, false);
        block1->addEntry("key4", "value4444", 9, false);
        block1->addEntry("key4", "value444", 8, false);
        block1->addEntry("key4", "value44", 7, false);
        block1->addEntry("key4", "value4", 4, false);
        block1->addEntry("key5", "value5555", 8, false);
        block1->addEntry("key5", "value555", 7, false);
        block1->addEntry("key5", "value55", 6, false);
        block1->addEntry("key5", "value5", 5, false);
        block1->addEntry("key6", "value6", 6, false);

        encodedP = block1->encode();
    }

    std::shared_ptr<Block> block2 = Block::decode(encodedP);

    auto result =
        block2->getMonotonyPredicateIters(7, [](const std::string &key)
                                          {
                                              if (key < "key2")
                                              {
                                                  return 1;
                                              }
                                              if (key >= "key6")
                                              {
                                                  return -1;
                                              }
                                              return 0;
                                          });
    EXPECT_TRUE(result.has_value());
    auto [itBegin, itEnd] = result.value();

    EXPECT_EQ((*itEnd)->first, "key6");

    EXPECT_EQ((*itBegin)->first, "key2");
    EXPECT_EQ((*itBegin)->second, "value2");

    ++(*itBegin);
    EXPECT_EQ((*itBegin)->first, "key3");

    ++(*itBegin);
    EXPECT_EQ((*itBegin)->first, "key4");
    EXPECT_EQ((*itBegin)->second, "value44");

    // 遍历打印
    result = block2->getMonotonyPredicateIters(6, [](const std::string &key)
                                               {
                                                   if (key < "key2")
                                                   {
                                                       return 1;
                                                   }
                                                   if (key >= "key7")
                                                   {
                                                       return -1;
                                                   }
                                                   return 0;
                                               });
    auto [itBegin2, itEnd2] = result.value();

    std::vector<std::string> results;
    for (auto it = itBegin2; (*it) != (*itEnd2); ++(*it))
    {
        results.push_back((*it)->second);
    }

    std::vector<std::string> expected = {"value2", "value3", "value4", "value55",
                                         "value6"};
    EXPECT_EQ(results, expected);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    return RUN_ALL_TESTS();
}
