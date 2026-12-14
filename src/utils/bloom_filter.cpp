// include/utils/bloom_filter.cpp

#include "utils/bloom_filter.h"
#include <cstring>
#include <functional>
#include <cmath>
#include <string>

namespace tiny_lsm
{

BloomFilter::BloomFilter() {};

// 构造函数，初始化布隆过滤器
// expected_elements: 预期插入的元素数量
// false_positive_rate: 允许的假阳性率
BloomFilter::BloomFilter(size_t expectedElements, double falsePositiveRate)
    : m_expectedElements(expectedElements)
    , m_falsePositiveRate(falsePositiveRate)
{
    // 计算布隆过滤器的位数组大小
    double m = -static_cast<double>(expectedElements) *
               std::log(falsePositiveRate) / std::pow(std::log(2), 2);

    m_numBits = static_cast<size_t>(std::ceil(m));

    // 计算哈希函数的数量
    m_numHashes =
        static_cast<size_t>(std::ceil(m / expectedElements * std::log(2)));

    // #ifdef LSM_DEBUG
    //   std::cout << "Calculated m: " << m << std::endl;
    //   std::cout << "Calculated num_bits_: " << num_bits_ << std::endl;
    //   std::cout << "Calculated num_hashes_: " << num_hashes_ << std::endl;
    // #endif

    // 初始化位数组
    m_bits.resize(m_numBits, false);
}

void BloomFilter::add(const std::string &key)
{
    // 对每个哈希函数计算哈希值，并将对应位置的位设置为true
    for (size_t i = 0; i < m_numHashes; ++i)
    {
        m_bits[hash(key, i)] = true;
    }
}

//  如果key可能存在于布隆过滤器中，返回true；否则返回false
bool BloomFilter::possiblyContains(const std::string &key) const
{
    // 对每个哈希函数计算哈希值，检查对应位置的位是否都为true
    for (size_t i = 0; i < m_numHashes; ++i)
    {
        auto bitIdx = hash(key, i);
        if (!m_bits[bitIdx])
        {
            return false;
        }
    }
    return true;
}

// 清空布隆过滤器
void BloomFilter::clear()
{
    m_bits.assign(m_bits.size(), false);
}

size_t BloomFilter::hash1(const std::string &key) const
{
    std::hash<std::string> hasher;
    return hasher(key);
}

size_t BloomFilter::hash2(const std::string &key) const
{
    std::hash<std::string> hasher;
    return hasher(key + "salt");
}

size_t BloomFilter::hash(const std::string &key, size_t idx) const
{
    auto h1 = hash1(key);
    auto h2 = hash2(key);
    return (h1 + idx * h2) % m_numBits;
}

// 编码布隆过滤器为 std::vector<uint8_t>
std::vector<uint8_t> BloomFilter::encode()
{
    std::vector<uint8_t> data;

    // 编码 expected_elements_
    data.insert(data.end(),
                reinterpret_cast<const uint8_t *>(&m_expectedElements),
                reinterpret_cast<const uint8_t *>(&m_expectedElements) +
                    sizeof(m_expectedElements));

    // 编码 false_positive_rate_
    data.insert(data.end(),
                reinterpret_cast<const uint8_t *>(&m_falsePositiveRate),
                reinterpret_cast<const uint8_t *>(&m_falsePositiveRate) +
                    sizeof(m_falsePositiveRate));

    // 编码 num_bits_
    data.insert(data.end(), reinterpret_cast<const uint8_t *>(&m_numBits),
                reinterpret_cast<const uint8_t *>(&m_numBits) +
                    sizeof(m_numBits));

    // 编码 num_hashes_
    data.insert(data.end(), reinterpret_cast<const uint8_t *>(&m_numHashes),
                reinterpret_cast<const uint8_t *>(&m_numHashes) +
                    sizeof(m_numHashes));

    // 编码 bits_
    size_t numBytes = (m_numBits + 7) / 8; // 向上取整以对齐字节
    for (size_t i = 0; i < numBytes; ++i)
    {
        uint8_t byte = 0;
        for (size_t j = 0; j < 8; ++j)
        {
            if (i * 8 + j < m_numBits)
            {
                byte |= (m_bits[i * 8 + j] << j);
            }
        }
        data.push_back(byte);
    }

    return data;
}

// 从 std::vector<uint8_t> 解码布隆过滤器
BloomFilter BloomFilter::decode(const std::vector<uint8_t> &data)
{
    size_t index = 0;

    // 解码 expected_elements_
    size_t expectedElements;
    std::memcpy(&expectedElements, &data[index], sizeof(expectedElements));
    index += sizeof(expectedElements);

    // 解码 false_positive_rate_
    double falsePositiveRate;
    std::memcpy(&falsePositiveRate, &data[index], sizeof(falsePositiveRate));
    index += sizeof(falsePositiveRate);

    // 解码 num_bits_
    size_t numBits;
    std::memcpy(&numBits, &data[index], sizeof(numBits));
    index += sizeof(numBits);

    // 解码 num_hashes_
    size_t numHashes;
    std::memcpy(&numHashes, &data[index], sizeof(numHashes));
    index += sizeof(numHashes);

    // 解码 bits_
    std::vector<bool> bits(numBits, false);
    size_t numBytes = (numBits + 7) / 8;
    for (size_t i = 0; i < numBytes; ++i)
    {
        uint8_t byte = data[index++];
        for (size_t j = 0; j < 8; ++j)
        {
            if (i * 8 + j < numBits)
            {
                bits[i * 8 + j] = (byte >> j) & 1;
            }
        }
    }

    BloomFilter bf;
    bf.m_expectedElements = expectedElements;
    bf.m_falsePositiveRate = falsePositiveRate;
    bf.m_numBits = numBits;
    bf.m_numHashes = numHashes;
    bf.m_bits = bits;

    return bf;
}
} // namespace tiny_lsm
