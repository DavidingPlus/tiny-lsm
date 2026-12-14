// include/utils/bloom_filter.h

#ifndef _TINY_LSM_UTILS_BLOOM_FILTER_H_INCLUDED_
#define _TINY_LSM_UTILS_BLOOM_FILTER_H_INCLUDED_

#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace tiny_lsm
{

class BloomFilter
{

public:

    // 构造函数，初始化布隆过滤器
    // expected_elements: 预期插入的元素数量
    // false_positive_rate: 允许的假阳性率
    BloomFilter();

    BloomFilter(size_t expectedElements, double falsePositiveRate);

    BloomFilter(size_t expectedElements, double falsePositiveRate,
                size_t numBits);

    void add(const std::string &key);

    // 如果key可能存在于布隆过滤器中，返回true；否则返回false
    bool possiblyContains(const std::string &key) const;

    // 清空布隆过滤器
    void clear();

    std::vector<uint8_t> encode();

    static BloomFilter decode(const std::vector<uint8_t> &data);

private:

    // 布隆过滤器的位数组大小
    size_t m_expectedElements;

    // 允许的假阳性率
    double m_falsePositiveRate;

    size_t m_numBits;

    // 哈希函数的数量
    size_t m_numHashes;

    // 布隆过滤器的位数组
    std::vector<bool> m_bits;

private:

    // 第一个哈希函数
    // 返回值: 哈希值
    size_t hash1(const std::string &key) const;

    // 第二个哈希函数
    // 返回值: 哈希值
    size_t hash2(const std::string &key) const;

    size_t hash(const std::string &key, size_t idx) const;
};
} // namespace tiny_lsm


#endif
