#include "sst/sst_iterator.h"
#include "sst/sst.h"
#include <cstddef>
#include <optional>
#include <stdexcept>

namespace tiny_lsm
{

// predicate返回值:
//   0: 谓词
//   >0: 不满足谓词, 需要向右移动
//   <0: 不满足谓词, 需要向左移动
std::optional<std::pair<SstIterator, SstIterator>> sstItersMonotonyPredicate(
    std::shared_ptr<SST> sst, uint64_t trancId,
    std::function<int(const std::string &)> predicate)
{
    std::optional<SstIterator> finalBegin = std::nullopt;
    std::optional<SstIterator> finalEnd = std::nullopt;
    for (int blockIdx = 0; blockIdx < sst->m_metaEntries.size(); blockIdx++)
    {
        auto block = sst->readBlock(blockIdx);

        BlockMeta &metaI = sst->m_metaEntries[blockIdx];
        if (predicate(metaI.m_firstKey) < 0)
        {
            break;
        }
        if (predicate(metaI.m_lastKey) > 0)
        {
            continue;
        }

        auto resultI = block->getMonotonyPredicateIters(trancId, predicate);
        if (resultI.has_value())
        {
            auto [iBegin, iEnd] = resultI.value();
            if (!finalBegin.has_value())
            {
                auto tmpIt = SstIterator(sst, trancId);
                tmpIt.setBlockIdx(blockIdx);
                tmpIt.setBlockIt(iBegin);
                finalBegin = tmpIt;
            }
            auto tmpIt = SstIterator(sst, trancId);
            tmpIt.setBlockIdx(blockIdx);
            tmpIt.setBlockIt(iEnd);
            if (tmpIt.isEnd() && tmpIt.m_blockIdx == sst->numBlocks())
            {
                tmpIt.setBlockIt(nullptr);
            }
            finalEnd = tmpIt;
        }
    }
    if (!finalBegin.has_value() || !finalEnd.has_value())
    {
        return std::nullopt;
    }
    return std::make_pair(finalBegin.value(), finalEnd.value());
}

SstIterator::SstIterator(std::shared_ptr<SST> sst, uint64_t trancId,
                         bool keepAllVersions)
    : m_sst(sst)
    , m_blockIdx(0)
    , m_blockIt(nullptr)
    , m_maxTrancId(trancId)
    , m_keepAllVersions(keepAllVersions)
{
    if (m_sst)
    {
        seekFirst();
    }
}

SstIterator::SstIterator(std::shared_ptr<SST> sst, const std::string &key,
                         uint64_t trancId, bool keepAllVersions)
    : m_sst(sst)
    , m_blockIdx(0)
    , m_blockIt(nullptr)
    , m_maxTrancId(trancId)
    , m_keepAllVersions(keepAllVersions)
{
    if (m_sst)
    {
        seek(key);
    }
}

void SstIterator::setBlockIdx(size_t idx)
{
    m_blockIdx = idx;
}

void SstIterator::setBlockIt(std::shared_ptr<BlockIterator> it)
{
    m_blockIt = it;
}

void SstIterator::seekFirst()
{
    if (!m_sst || m_sst->numBlocks() == 0)
    {
        m_blockIt = nullptr;
        return;
    }

    m_blockIdx = 0;
    auto block = m_sst->readBlock(m_blockIdx);
    m_blockIt = std::make_shared<BlockIterator>(block, 0, m_maxTrancId,
                                                m_keepAllVersions);
}

void SstIterator::seek(const std::string &key)
{
    if (!m_sst)
    {
        m_blockIt = nullptr;
        return;
    }

    try
    {
        m_blockIdx = m_sst->findBlockIdx(key);
        if (m_blockIdx == -1 || m_blockIdx >= m_sst->numBlocks())
        {
            // 置为 end
            // TODO: 这个边界情况需要添加单元测试
            m_blockIt = nullptr;
            m_blockIdx = m_sst->numBlocks();
            return;
        }
        auto block = m_sst->readBlock(m_blockIdx);
        if (!block)
        {
            m_blockIt = nullptr;
            return;
        }
        m_blockIt = std::make_shared<BlockIterator>(block, key, m_maxTrancId,
                                                    m_keepAllVersions);
        if (m_blockIt->isEnd())
        {
            // block 中找不到
            m_blockIdx = m_sst->numBlocks();
            m_blockIt = nullptr;
            return;
        }
    }
    catch (const std::exception &)
    {
        m_blockIt = nullptr;
        return;
    }
}

std::string SstIterator::key()
{
    if (!m_blockIt)
    {
        throw std::runtime_error("Iterator is invalid");
    }
    return (*m_blockIt)->first;
}

std::string SstIterator::value()
{
    if (!m_blockIt)
    {
        throw std::runtime_error("Iterator is invalid");
    }
    return m_sst->resolveValue((*m_blockIt)->second);
}

BaseIterator &SstIterator::operator++()
{
    if (!m_blockIt)
    { // 添加空指针检查
        return *this;
    }
    ++(*m_blockIt);
    if (m_blockIt->isEnd())
    {
        m_blockIdx++;
        if (m_blockIdx < m_sst->numBlocks())
        {
            // 读取下一个block
            auto nextBlock = m_sst->readBlock(m_blockIdx);
            BlockIterator newBlkIt(nextBlock, 0, m_maxTrancId,
                                   m_keepAllVersions);
            (*m_blockIt) = newBlkIt;
        }
        else
        {
            // 没有下一个block
            m_blockIt = nullptr;
        }
    }
    return *this;
}

bool SstIterator::operator==(const BaseIterator &other) const
{
    if (other.getType() != IteratorType::SST_ITERATOR)
    {
        return false;
    }
    auto other2 = dynamic_cast<const SstIterator &>(other);
    if (m_sst != other2.m_sst || m_blockIdx != other2.m_blockIdx)
    {
        return false;
    }

    if (!m_blockIt && !other2.m_blockIt)
    {
        return true;
    }

    if (!m_blockIt || !other2.m_blockIt)
    {
        return false;
    }

    return *m_blockIt == *other2.m_blockIt;
}

bool SstIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

SstIterator::value_type SstIterator::operator*() const
{
    if (!m_blockIt)
    {
        throw std::runtime_error("Iterator is invalid");
    }
    auto raw = (**m_blockIt);
    raw.second = m_sst->resolveValue(raw.second);
    return raw;
}

IteratorType SstIterator::getType() const
{
    return IteratorType::SST_ITERATOR;
}

uint64_t SstIterator::getTrancId() const
{
    if (m_keepAllVersions && m_blockIt)
    {
        return m_blockIt->getCurTrancId();
    }
    return m_maxTrancId;
}

bool SstIterator::isEnd() const
{
    return !m_blockIt;
}

bool SstIterator::isValid() const
{
    return m_blockIt && !m_blockIt->isEnd() &&
           m_blockIdx < m_sst->numBlocks();
}

SstIterator::pointer SstIterator::operator->() const
{
    updateCurrent();
    return &(*m_cachedValue);
}

void SstIterator::updateCurrent() const
{
    if (!m_cachedValue && m_blockIt && !m_blockIt->isEnd())
    {
        auto raw = *(*m_blockIt);
        raw.second = m_sst->resolveValue(raw.second);
        m_cachedValue = raw;
    }
}

uint64_t SstIterator::getCurTrancId() const
{
    if (!m_blockIt)
    {
        return 0;
    }
    return m_blockIt->getCurTrancId();
}

std::pair<HeapIterator, HeapIterator>
SstIterator::mergeSstIterator(std::vector<SstIterator> iterVec,
                              uint64_t trancId, bool keepAllVersions)
{
    if (iterVec.empty())
    {
        return std::make_pair(HeapIterator(), HeapIterator());
    }

    HeapIterator itBegin(false, keepAllVersions); // 不跳过删除元素
    for (auto &iter : iterVec)
    {
        while (iter.isValid() && !iter.isEnd())
        {
            itBegin.m_items.emplace(
                iter.key(), iter.m_sst->resolveValue(iter.m_blockIt->operator*().second),
                -iter.m_sst->getSstId(), 0,
                iter.getCurTrancId()); // ! 此处的level暂时没有作用, 都作用于同一层的比较
            ++iter;
        }
    }
    return std::make_pair(itBegin, HeapIterator());
}
} // namespace tiny_lsm
