#include "logger/logger.h"
#include "utils/bloom_filter.h"
#include "utils/cursor.h"
#include "utils/files.h"
#include <filesystem>
#include <gtest/gtest.h>
#include <random>


using namespace ::tiny_lsm;

class FileTest : public ::testing::Test
{

protected:

    void SetUp() override
    {
        // 确保测试目录存在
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

    // 生成随机数据
    std::vector<uint8_t> generateRandomData(size_t size)
    {
        std::vector<uint8_t> data(size);
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 255);

        for (size_t i = 0; i < size; ++i)
        {
            data[i] = static_cast<uint8_t>(dis(gen));
        }
        return data;
    }
};

// 测试基本的写入和读取
TEST_F(FileTest, BasicWriteAndRead)
{
    const std::string kPath = "test_data/basic.dat";
    std::vector<uint8_t> data = {1, 2, 3, 4, 5};

    // 写入文件
    auto file = FileObj::createAndWrite(kPath, data);
    EXPECT_EQ(file.size(), data.size());

    // 重新打开并读取
    auto openedFile = FileObj::open(kPath, false);
    EXPECT_EQ(openedFile.size(), data.size());

    auto readData = openedFile.readToSlice(0, data.size());
    EXPECT_EQ(readData, data);
}

// 测试大文件
TEST_F(FileTest, LargeFile)
{
    const std::string kPath = "test_data/large.dat";
    const size_t kSize = 1024 * 1024; // 1MB
    auto data = generateRandomData(kSize);

    // 写入大文件
    auto file = FileObj::createAndWrite(kPath, data);
    EXPECT_EQ(file.size(), kSize);

    // 分块读取并验证
    auto openedFile = FileObj::open(kPath, false);
    const size_t kChunkSize = 1024;

    for (size_t offset = 0; offset < kSize; offset += kChunkSize)
    {
        size_t currentChunk = std::min(kChunkSize, kSize - offset);
        auto chunk = openedFile.readToSlice(offset, currentChunk);

        // 验证每个块的数据
        for (size_t i = 0; i < currentChunk; ++i)
        {
            EXPECT_EQ(chunk[i], data[offset + i]);
        }
    }
}

// 测试部分读取
TEST_F(FileTest, PartialRead)
{
    const std::string kPath = "test_data/partial.dat";
    std::vector<uint8_t> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    auto file = FileObj::createAndWrite(kPath, data);
    auto openedFile = FileObj::open(kPath, false);

    // 读取中间部分
    auto middle = openedFile.readToSlice(2, 3);
    EXPECT_EQ(middle.size(), 3);
    EXPECT_EQ(middle[0], 3);
    EXPECT_EQ(middle[1], 4);
    EXPECT_EQ(middle[2], 5);

    // 读取开头
    auto start = openedFile.readToSlice(0, 2);
    EXPECT_EQ(start[0], 1);
    EXPECT_EQ(start[1], 2);

    // 读取结尾
    auto end = openedFile.readToSlice(8, 2);
    EXPECT_EQ(end[0], 9);
    EXPECT_EQ(end[1], 10);
}

// 测试错误情况
TEST_F(FileTest, ErrorCases)
{
    const std::string kPath = "test_data/error.dat";
    std::vector<uint8_t> data = {1, 2, 3};

    auto file = FileObj::createAndWrite(kPath, data);
    auto openedFile = FileObj::open(kPath, false);

    // 测试越界读取
    EXPECT_THROW(openedFile.readToSlice(2, 2), std::out_of_range);
    EXPECT_THROW(openedFile.readToSlice(3, 1), std::out_of_range);
    EXPECT_THROW(openedFile.readToSlice(0, 4), std::out_of_range);

    // 测试打开不存在的文件
    EXPECT_THROW(FileObj::open("nonexistent.dat", false), std::runtime_error);
}

// 测试移动语义
TEST_F(FileTest, MoveSemantics)
{
    const std::string kPath = "test_data/move.dat";
    std::vector<uint8_t> data = {1, 2, 3};

    // 测试移动构造
    auto file1 = FileObj::createAndWrite(kPath, data);
    FileObj file2 = std::move(file1);

    // 验证移动后的对象可以正常工作
    auto readData = file2.readToSlice(0, data.size());
    EXPECT_EQ(readData, data);
}

#ifndef _WIN32
TEST_F(FileTest, TruncateFile)
{
    const std::string kPath = "test_data/truncate.dat";
    std::vector<uint8_t> data = {10, 20, 30, 40, 50, 60, 70, 80};

    // 创建并写入文件
    auto file = FileObj::createAndWrite(kPath, data);
    EXPECT_EQ(file.size(), data.size());

    // 截断到更小
    size_t newSize = 4;
    EXPECT_TRUE(file.truncate(newSize));
    EXPECT_EQ(file.size(), newSize);

    // 重新打开并验证内容
    auto openedFile = FileObj::open(kPath, false);
    EXPECT_EQ(openedFile.size(), newSize);
    auto truncatedData = openedFile.readToSlice(0, newSize);
    EXPECT_EQ(truncatedData.size(), newSize);
    for (size_t i = 0; i < newSize; ++i)
    {
        EXPECT_EQ(truncatedData[i], data[i]);
    }

    // 截断到0
    EXPECT_TRUE(file.truncate(0));
    EXPECT_EQ(file.size(), 0);
    auto reopenedFile = FileObj::open(kPath, false);
    EXPECT_EQ(reopenedFile.size(), 0);
}
#endif

TEST_F(FileTest, MixedWriteAndAppendIntegers)
{
    const std::string kPath = "test_data/mixed_rw.dat";

    uint8_t u8 = 0x12;
    uint16_t u16 = 0x3456;
    uint32_t u32 = 0x789ABCDE;
    uint64_t u64 = 0x1122334455667788ULL;
    int i32 = -654321;

    // 先用指定偏移写入
    {
        auto file = FileObj::createAndWrite(kPath, {});
        EXPECT_TRUE(file.writeUint8(0, u8));
        EXPECT_TRUE(file.writeUint16(1, u16));
        EXPECT_TRUE(file.writeUint32(3, u32));
        file.sync();

        // 再追加写入
        EXPECT_TRUE(file.appendUint64(u64));
        EXPECT_TRUE(file.appendInt(i32));
        file.sync();
    }

    // 读取并校验
    {
        auto file = FileObj::open(kPath, false);
        EXPECT_EQ(file.readUint8(0), u8);
        EXPECT_EQ(file.readUint16(1), u16);
        EXPECT_EQ(file.readUint32(3), u32);

        // 追加部分的偏移
        size_t offsetU64 = 7; // 0+1+2+4=7
        size_t offsetI32 = offsetU64 + sizeof(uint64_t);

        EXPECT_EQ(file.readUint64(offsetU64), u64);

        std::vector<uint8_t> buf = file.readToSlice(offsetI32, sizeof(int));
        int readI32;
        ::memcpy(&readI32, buf.data(), sizeof(int));
        EXPECT_EQ(readI32, i32);
    }
}

TEST_F(FileTest, CursorReadWrite)
{
    const std::string kPath = "test_data/cursor_rw.dat";
    std::vector<uint8_t> data = {10, 20, 30, 40, 50};

    // 创建文件并写入数据
    {
        auto file = FileObj::createAndWrite(kPath, data);

        // 获取Cursor
        Cursor cursor = file.getCursor(file);

        // 读取前3个字节
        std::vector<uint8_t> buf = cursor.read(3);
        EXPECT_EQ(buf[0], 10);
        EXPECT_EQ(buf[1], 20);
        EXPECT_EQ(buf[2], 30);

        // 写入新数据到当前位置（应为offset=3）
        uint8_t newVal = 99;
        cursor.writeUint8(newVal);
    }

    // 重新读取文件验证写入
    auto reopened = FileObj::open(kPath, false);
    auto readBack = reopened.readToSlice(3, 2);
    EXPECT_EQ(readBack[0], 99);
    EXPECT_EQ(readBack[1], 50);
}

// 综合测试布隆过滤器的功能
TEST(BloomFilterTest, ComprehensiveTest)
{
    // 创建布隆过滤器，预期插入1000个元素，假阳性率为0.01
    BloomFilter bf(1000, 0.1);

    // 添加一些键
    for (int i = 0; i < 1000; ++i)
    {
        bf.add("key" + std::to_string(i));
    }

    // 检查存在的键
    for (int i = 0; i < 1000; ++i)
    {
        EXPECT_TRUE(bf.possiblyContains("key" + std::to_string(i)))
            << "Key key" << i << " should be found in the Bloom Filter";
    }

    // 检查不存在的键
    int falsePositives = 0;
    for (int i = 1000; i < 2000; ++i)
    {
        if (bf.possiblyContains("key" + std::to_string(i)))
        {
            ++falsePositives;
        }
    }

    // 计算假阳性率
    double falsePositiveRate = static_cast<double>(falsePositives) / 1000;

    // 预期的假阳性率是0.1，允许一些误差（例如0.2）
    EXPECT_LE(falsePositiveRate, 0.2)
        << "False positive rate should be less than or equal to 0.2, but got "
        << falsePositiveRate;

    // 输出假阳性率
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    return RUN_ALL_TESTS();
}
