#include "block/block_iterator.h"
#include "block/block.h"
#include <cstdint>
#include <memory>
#include <stdexcept>


class Block;

namespace tiny_lsm
{
BlockIterator::BlockIterator(std::shared_ptr<Block> b, size_t index,
                             uint64_t trancId, bool keepAllVersions)
    : block(b)
    , m_currentIndex(index)
    , m_trancId(trancId)
    , m_cachedValue(std::nullopt)
    , m_keepAllVersions(keepAllVersions)
{
    skipByTrancId();
}

BlockIterator::BlockIterator(std::shared_ptr<Block> b, const std::string &key,
                             uint64_t trancId, bool keepAllVersions)
    : block(b)
    , m_trancId(trancId)
    , m_cachedValue(std::nullopt)
    , m_keepAllVersions(keepAllVersions)
{
    auto keyIdxOps = block->getIdxBinary(key, trancId);
    if (keyIdxOps.has_value())
    {
        m_currentIndex = keyIdxOps.value();
    }
    else
    {
        m_currentIndex = block->m_offsets.size();
    }
}

// BlockIterator::BlockIterator(std::shared_ptr<Block> b, uint64_t tranc_id)
//     : block(b), current_index(0), tranc_id_(tranc_id),
//       cached_value(std::nullopt) {
//   skip_by_tranc_id();
// }

BlockIterator::pointer BlockIterator::operator->() const
{
    updateCurrent();
    return &(*m_cachedValue);
}

BlockIterator &BlockIterator::operator++()
{
    if (block && m_currentIndex < block->size())
    {
        auto prevIdx = m_currentIndex;
        auto prevOffset = block->getOffsetAt(prevIdx);
        auto prevEntry = block->getEntryAt(prevOffset);

        ++m_currentIndex;

        // 跳过相同的key
        if (!m_keepAllVersions)
        {
            while (block && m_currentIndex < block->size())
            {
                auto curOffset = block->getOffsetAt(m_currentIndex);
                auto curEntry = block->getEntryAt(curOffset);
                if (curEntry.m_key != prevEntry.m_key)
                {
                    break;
                }
                // 可能会连续出现多个key, 但由不同事务创建, 同样的key直接跳过
                ++m_currentIndex;
            }
        }

        // 出现不同的key时, 还需要跳过不可见事务的键值对
        skipByTrancId();
    }
    return *this;
}

bool BlockIterator::operator==(const BlockIterator &other) const
{
    if (block == nullptr && other.block == nullptr)
    {
        return true;
    }
    if (block == nullptr || other.block == nullptr)
    {
        return false;
    }
    auto cmp = block == other.block && m_currentIndex == other.m_currentIndex;
    return cmp;
}

bool BlockIterator::operator!=(const BlockIterator &other) const
{
    return !(*this == other);
}

BlockIterator::value_type BlockIterator::operator*() const
{
    if (!block || m_currentIndex >= block->size())
    {
        throw std::out_of_range("Iterator out of range");
    }

    // 使用缓存避免重复解析
    if (!m_cachedValue.has_value())
    {
        size_t offset = block->getOffsetAt(m_currentIndex);
        m_cachedValue =
            std::make_pair(block->getKeyAt(offset), block->getValueAt(offset));
    }
    return *m_cachedValue;
}

bool BlockIterator::isEnd()
{
    return m_currentIndex == block->m_offsets.size();
}

uint64_t BlockIterator::getCurTrancId() const
{
    if (!block || m_currentIndex >= block->m_offsets.size())
    {
        return 0;
    }
    size_t offset = block->getOffsetAt(m_currentIndex);
    return block->getTrancIdAt(offset);
}

void BlockIterator::updateCurrent() const
{
    if (!m_cachedValue && m_currentIndex < block->m_offsets.size())
    {
        size_t offset = block->getOffsetAt(m_currentIndex);
        m_cachedValue =
            std::make_pair(block->getKeyAt(offset), block->getValueAt(offset));
    }
}

void BlockIterator::skipByTrancId()
{
    if (m_trancId == 0)
    {
        // 没有开启事务功能
        m_cachedValue = std::nullopt;
        return;
    }

    while (m_currentIndex < block->m_offsets.size())
    {
        size_t offset = block->getOffsetAt(m_currentIndex);
        auto trancId = block->getTrancIdAt(offset);
        if (trancId <= m_trancId)
        {
            // 位置合法
            break;
        }
        // 否则跳过不可见事务的键值对
        ++m_currentIndex;
    }
    m_cachedValue = std::nullopt;
}
} // namespace tiny_lsm
