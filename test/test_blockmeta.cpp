#include "block/blockmeta.h"
#include "logger/logger.h"
#include <gtest/gtest.h>


using namespace ::tiny_lsm;

namespace tiny_lsm
{
class BlockMetaTest : public ::testing::Test
{
    friend class BlockMeta;

protected:

    // 创建一组测试用的 BlockMeta，确保 key 有序
    std::vector<BlockMeta> createTestMetas()
    {
        std::vector<BlockMeta> metas;

        // Block 1: offset=0, "a100" -> "a199"
        BlockMeta meta1;
        meta1.m_offset = 0;
        meta1.m_firstKey = "a100";
        meta1.m_lastKey = "a199";
        metas.push_back(meta1);

        // Block 2: offset=100, "a200" -> "a299"
        BlockMeta meta2;
        meta2.m_offset = 100;
        meta2.m_firstKey = "a200";
        meta2.m_lastKey = "a299";
        metas.push_back(meta2);

        // Block 3: offset=200, "a300" -> "a399"
        BlockMeta meta3;
        meta3.m_offset = 200;
        meta3.m_firstKey = "a300";
        meta3.m_lastKey = "a399";
        metas.push_back(meta3);

        return metas;
    }
};
} // namespace tiny_lsm

// 测试基本的编码和解码功能
TEST_F(BlockMetaTest, BasicEncodeDecodeTest)
{
    // 1. 创建测试数据
    auto originalMetas = createTestMetas();
    std::vector<uint8_t> encodedData;

    // 2. 编码
    BlockMeta::encodeMetaToSlice(originalMetas, encodedData);
    EXPECT_FALSE(encodedData.empty());

    // 3. 解码
    auto decodedMetas = BlockMeta::decodeMetaFromSlice(encodedData);

    // 4. 验证
    ASSERT_EQ(originalMetas.size(), decodedMetas.size());
    for (size_t i = 0; i < originalMetas.size(); i++)
    {
        EXPECT_EQ(originalMetas[i].m_offset, decodedMetas[i].m_offset);
        EXPECT_EQ(originalMetas[i].m_firstKey, decodedMetas[i].m_firstKey);
        EXPECT_EQ(originalMetas[i].m_lastKey, decodedMetas[i].m_lastKey);
    }
}

// 测试空数据的处理
TEST_F(BlockMetaTest, EmptyMetaTest)
{
    std::vector<BlockMeta> emptyMetas;
    std::vector<uint8_t> encodedData;

    // 编码空数据
    BlockMeta::encodeMetaToSlice(emptyMetas, encodedData);
    EXPECT_FALSE(encodedData.empty()); // 至少应该包含元素个数和哈希值

    // 解码空数据
    auto decodedMetas = BlockMeta::decodeMetaFromSlice(encodedData);
    EXPECT_TRUE(decodedMetas.empty());
}

// 测试特殊字符的处理
TEST_F(BlockMetaTest, SpecialCharTest)
{
    std::vector<BlockMeta> metas;
    BlockMeta meta;
    meta.m_offset = 0;
    meta.m_firstKey = std::string("key\0with\0null", 12);
    meta.m_lastKey = std::string("value\0with\0null", 14);
    metas.push_back(meta);

    std::vector<uint8_t> encodedData;
    BlockMeta::encodeMetaToSlice(metas, encodedData);

    auto decodedMetas = BlockMeta::decodeMetaFromSlice(encodedData);
    ASSERT_EQ(decodedMetas.size(), 1);
    EXPECT_EQ(decodedMetas[0].m_firstKey, std::string("key\0with\0null", 12));
    EXPECT_EQ(decodedMetas[0].m_lastKey, std::string("value\0with\0null", 14));
}

// 测试错误处理
TEST_F(BlockMetaTest, ErrorHandlingTest)
{
    // 测试解码无效数据
    std::vector<uint8_t> invalidData = {0x00, 0x01, 0x02};
    EXPECT_THROW(BlockMeta::decodeMetaFromSlice(invalidData),
                 std::runtime_error);
}

// 修改大数据量测试，确保 key 有序
TEST_F(BlockMetaTest, LargeDataTest)
{
    std::vector<BlockMeta> largeMetas;
    const int kN = 1000;

    // 创建大量有序数据
    for (int i = 0; i < kN; i++)
    {
        BlockMeta meta;
        meta.m_offset = i * 100;

        // 使用格式化确保 key 有序
        char firstKey[16], lastKey[16];
        snprintf(firstKey, sizeof(firstKey), "key%03d00", i); // 例如: key00000
        snprintf(lastKey, sizeof(lastKey), "key%03d99", i);   // 例如: key00099

        meta.m_firstKey = firstKey;
        meta.m_lastKey = lastKey;
        largeMetas.push_back(meta);
    }

    // 编码和解码
    std::vector<uint8_t> encodedData;
    BlockMeta::encodeMetaToSlice(largeMetas, encodedData);
    auto decodedMetas = BlockMeta::decodeMetaFromSlice(encodedData);

    // 验证
    ASSERT_EQ(largeMetas.size(), decodedMetas.size());
    for (int i = 0; i < kN; i++)
    {
        EXPECT_EQ(largeMetas[i].m_offset, decodedMetas[i].m_offset);
        EXPECT_EQ(largeMetas[i].m_firstKey, decodedMetas[i].m_firstKey);
        EXPECT_EQ(largeMetas[i].m_lastKey, decodedMetas[i].m_lastKey);

        // 验证相邻 block 之间的顺序
        if (i > 0)
        {
            EXPECT_LT(decodedMetas[i - 1].m_lastKey, decodedMetas[i].m_firstKey);
        }
    }
}

// 添加顺序性测试
TEST_F(BlockMetaTest, OrderTest)
{
    auto metas = createTestMetas();

    // 验证每个 block 内的顺序
    for (const auto &meta : metas)
    {
        EXPECT_LT(meta.m_firstKey, meta.m_lastKey);
    }

    // 验证相邻 block 之间的顺序
    for (size_t i = 1; i < metas.size(); i++)
    {
        EXPECT_LT(metas[i - 1].m_lastKey, metas[i].m_firstKey);
    }
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    return RUN_ALL_TESTS();
}
