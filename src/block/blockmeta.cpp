#include "block/blockmeta.h"
#include <cstring>
#include <functional>
#include <stdexcept>

namespace tiny_lsm
{
BlockMeta::BlockMeta()
    : m_offset(0)
    , m_firstKey("")
    , m_lastKey("")
{
}

BlockMeta::BlockMeta(size_t offset, const std::string &firstKey,
                     const std::string &lastKey)
    : m_offset(offset)
    , m_firstKey(firstKey)
    , m_lastKey(lastKey)
{
}

void BlockMeta::encodeMetaToSlice(std::vector<BlockMeta> &metaEntries,
                                  std::vector<uint8_t> &metadata)
{
    // 1. 计算总大小：num_entries(32) + 所有entries的大小 + hash(32)
    uint32_t numEntries = metaEntries.size();
    size_t totalSize = sizeof(uint32_t); // num_entries

    // 计算所有entries的大小
    for (const auto &meta : metaEntries)
    {
        totalSize += sizeof(uint32_t) +       // offset
                     sizeof(uint16_t) +       // first_key_len
                     meta.m_firstKey.size() + // first_key
                     sizeof(uint16_t) +       // last_key_len
                     meta.m_lastKey.size();   // last_key
    }
    totalSize += sizeof(uint32_t); // hash

    // 2. 分配空间
    metadata.resize(totalSize);
    uint8_t *ptr = metadata.data();

    // 3. 写入元素个数
    memcpy(ptr, &numEntries, sizeof(uint32_t));
    ptr += sizeof(uint32_t);

    // 4. 写入每个entry
    for (const auto &meta : metaEntries)
    {
        // 写入 offset
        uint32_t offset32 = static_cast<uint32_t>(meta.m_offset);
        memcpy(ptr, &offset32, sizeof(uint32_t));
        ptr += sizeof(uint32_t);

        // 写入 first_key_len 和 first_key
        uint16_t firstKeyLen = meta.m_firstKey.size();
        memcpy(ptr, &firstKeyLen, sizeof(uint16_t));
        ptr += sizeof(uint16_t);
        memcpy(ptr, meta.m_firstKey.data(), firstKeyLen);
        ptr += firstKeyLen;

        // 写入 last_key_len 和 last_key
        uint16_t lastKeyLen = meta.m_lastKey.size();
        memcpy(ptr, &lastKeyLen, sizeof(uint16_t));
        ptr += sizeof(uint16_t);
        memcpy(ptr, meta.m_lastKey.data(), lastKeyLen);
        ptr += lastKeyLen;
    }

    // 5. 计算并写入hash
    const uint8_t *dataStart = metadata.data() + sizeof(uint32_t);
    const uint8_t *dataEnd = ptr;
    size_t dataLen = dataEnd - dataStart;

    // 使用 std::hash 计算哈希值
    uint32_t hash = std::hash<std::string_view>{}(
        std::string_view(reinterpret_cast<const char *>(dataStart), dataLen));

    memcpy(ptr, &hash, sizeof(uint32_t));
}

std::vector<BlockMeta>
BlockMeta::decodeMetaFromSlice(const std::vector<uint8_t> &metadata)
{
    std::vector<BlockMeta> metaEntries;

    // 1. 验证最小长度
    if (metadata.size() < sizeof(uint32_t) * 2)
    { // 至少要有num_entries和hash
        throw std::runtime_error("Invalid metadata size");
    }

    // 2. 读取元素个数
    uint32_t numEntries;
    const uint8_t *ptr = metadata.data();
    memcpy(&numEntries, ptr, sizeof(uint32_t));
    ptr += sizeof(uint32_t);

    // 3. 读取entries
    for (uint32_t i = 0; i < numEntries; ++i)
    {
        BlockMeta meta;

        // 读取 offset
        uint32_t offset32;
        memcpy(&offset32, ptr, sizeof(uint32_t));
        meta.m_offset = offset32;
        ptr += sizeof(uint32_t);

        // 读取 first_key
        uint16_t firstKeyLen;
        memcpy(&firstKeyLen, ptr, sizeof(uint16_t));
        ptr += sizeof(uint16_t);
        meta.m_firstKey.assign(reinterpret_cast<const char *>(ptr), firstKeyLen);
        ptr += firstKeyLen;

        // 读取 last_key
        uint16_t lastKeyLen;
        memcpy(&lastKeyLen, ptr, sizeof(uint16_t));
        ptr += sizeof(uint16_t);
        meta.m_lastKey.assign(reinterpret_cast<const char *>(ptr), lastKeyLen);
        ptr += lastKeyLen;

        metaEntries.push_back(meta);
    }

    // 4. 验证hash
    uint32_t storedHash;
    memcpy(&storedHash, ptr, sizeof(uint32_t));

    const uint8_t *dataStart = metadata.data() + sizeof(uint32_t);
    const uint8_t *dataEnd = ptr;
    size_t dataLen = dataEnd - dataStart;

    // 使用与编码时相同的 std::hash 计算哈希值
    uint32_t computedHash = std::hash<std::string_view>{}(
        std::string_view(reinterpret_cast<const char *>(dataStart), dataLen));

    if (storedHash != computedHash)
    {
        throw std::runtime_error("Metadata hash mismatch");
    }

    return metaEntries;
}
} // namespace tiny_lsm
