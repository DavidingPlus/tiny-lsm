#include "lsm/two_merge_iterator.h"

namespace tiny_lsm
{

TwoMergeIterator::TwoMergeIterator() {}

TwoMergeIterator::TwoMergeIterator(std::shared_ptr<BaseIterator> itA,
                                   std::shared_ptr<BaseIterator> itB,
                                   uint64_t maxTrancId,
                                   bool keepAllVersions)
    : m_itA(std::move(itA))
    , m_itB(std::move(itB))
    , m_maxTrancId(maxTrancId)
    , m_keepAllVersions(keepAllVersions)
{
    // 先跳过不可见的事务
    skipByTrancId();
    skipItB();               // 跳过与 it_a 重复的 key
    m_chooseA = chooseItA(); // 决定使用哪个迭代器
}

bool TwoMergeIterator::chooseItA()
{
    if (m_itA->isEnd())
    {
        return false;
    }
    if (m_itB->isEnd())
    {
        return true;
    }
    auto keyA = (**m_itA).first;
    auto keyB = (**m_itB).first;
    if (keyA != keyB)
    {
        return keyA < keyB; // 比较 key
    }
    // Same key: in keep_all_versions mode emit the larger tranc_id first so
    // that block entries remain in descending-tranc_id order, which is what
    // Block::adjust_idx_by_tranc_id expects.
    if (m_keepAllVersions)
    {
        return m_itA->getTrancId() > m_itB->getTrancId();
    }
    // Normal query mode: prefer it_a (newer, from memtable / higher level).
    return true;
}

void TwoMergeIterator::skipItB()
{
    if (m_keepAllVersions)
    {
        return;
    }
    if (!m_itA->isEnd() && !m_itB->isEnd() && (**m_itA).first == (**m_itB).first)
    {
        ++(*m_itB);
    }
}

void TwoMergeIterator::skipByTrancId()
{
    if (m_maxTrancId == 0)
    {
        return;
    }
    while (m_itA->getTrancId() > m_maxTrancId)
    {
        ++(*m_itA);
    }
    while (m_itB->getTrancId() > m_maxTrancId)
    {
        ++(*m_itB);
    }
}

BaseIterator &TwoMergeIterator::operator++()
{
    if (m_chooseA)
    {
        ++(*m_itA);
    }
    else
    {
        ++(*m_itB);
    }
    // 先跳过不可见的事务
    skipByTrancId();
    skipItB();               // 跳过重复的 key
    m_chooseA = chooseItA(); // 重新决定使用哪个迭代器
    return *this;
}

bool TwoMergeIterator::operator==(const BaseIterator &other) const
{
    if (other.getType() != IteratorType::TWO_MERGE_ITERATOR)
    {
        return false;
    }
    auto other2 = dynamic_cast<const TwoMergeIterator &>(other);
    if (this->isEnd() && other2.isEnd())
    {
        return true;
    }
    if (this->isEnd() || other2.isEnd())
    {
        return false;
    }
    return m_itA == other2.m_itA && m_itB == other2.m_itB &&
           m_chooseA == other2.m_chooseA;
}

bool TwoMergeIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

BaseIterator::value_type TwoMergeIterator::operator*() const
{
    if (m_chooseA)
    {
        return **m_itA;
    }
    else
    {
        return **m_itB;
    }
}

IteratorType TwoMergeIterator::getType() const
{
    return IteratorType::TWO_MERGE_ITERATOR;
}

uint64_t TwoMergeIterator::getTrancId() const
{
    if (m_keepAllVersions)
    {
        if (m_chooseA && m_itA && !m_itA->isEnd())
        {
            return m_itA->getTrancId();
        }
        if (!m_chooseA && m_itB && !m_itB->isEnd())
        {
            return m_itB->getTrancId();
        }
    }
    return m_maxTrancId;
}

bool TwoMergeIterator::isEnd() const
{
    if (m_itA == nullptr && m_itB == nullptr)
    {
        return true;
    }
    if (m_itA == nullptr)
    {
        return m_itB->isEnd();
    }
    if (m_itB == nullptr)
    {
        return m_itA->isEnd();
    }
    return m_itA->isEnd() && m_itB->isEnd();
}

bool TwoMergeIterator::isValid() const
{
    if (m_itA == nullptr && m_itB == nullptr)
    {
        return false;
    }
    if (m_itA == nullptr)
    {
        return m_itB->isValid();
    }
    if (m_itB == nullptr)
    {
        return m_itA->isValid();
    }
    return m_itA->isValid() || m_itB->isValid();
}

TwoMergeIterator::pointer TwoMergeIterator::operator->() const
{
    updateCurrent();
    return m_current.get();
}

void TwoMergeIterator::updateCurrent() const
{
    if (m_chooseA)
    {
        m_current = std::make_shared<value_type>(**m_itA);
    }
    else
    {
        m_current = std::make_shared<value_type>(**m_itB);
    }
}
} // namespace tiny_lsm
