#include "sst/concact_iterator.h"

namespace tiny_lsm
{

ConcactIterator::ConcactIterator(std::vector<std::shared_ptr<SST>> ssts,
                                 uint64_t trancId, bool keepAllVersions)
    : m_ssts(ssts)
    , m_curIter(nullptr, trancId)
    , m_curIdx(0)
    , m_maxTrancId(trancId)
    , m_keepAllVersions(keepAllVersions)
{
    if (!this->m_ssts.empty())
    {
        m_curIter = ssts[0]->begin(m_maxTrancId, m_keepAllVersions);
    }
}

BaseIterator &ConcactIterator::operator++()
{
    ++m_curIter;

    if (m_curIter.isEnd() || !m_curIter.isValid())
    {
        m_curIdx++;
        if (m_curIdx < m_ssts.size())
        {
            m_curIter = m_ssts[m_curIdx]->begin(m_maxTrancId, m_keepAllVersions);
        }
        else
        {
            m_curIter = SstIterator(nullptr, m_maxTrancId);
        }
    }
    return *this;
}

bool ConcactIterator::operator==(const BaseIterator &other) const
{
    if (other.getType() != IteratorType::CONCACT_ITERATOR)
    {
        return false;
    }
    auto other2 = dynamic_cast<const ConcactIterator &>(other);
    return other2.m_curIter == m_curIter;
}

bool ConcactIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

ConcactIterator::value_type ConcactIterator::operator*() const
{
    return *m_curIter;
}

IteratorType ConcactIterator::getType() const
{
    return IteratorType::CONCACT_ITERATOR;
}

uint64_t ConcactIterator::getTrancId() const
{
    if (m_keepAllVersions)
    {
        return m_curIter.getTrancId();
    }
    return m_maxTrancId;
}

bool ConcactIterator::isEnd() const
{
    return m_curIter.isEnd() || !m_curIter.isValid();
}

bool ConcactIterator::isValid() const
{
    return !m_curIter.isEnd() && m_curIter.isValid();
}

ConcactIterator::pointer ConcactIterator::operator->() const
{
    return m_curIter.operator->();
}

std::string ConcactIterator::key()
{
    return m_curIter.key();
}

std::string ConcactIterator::value()
{
    return m_curIter.value();
}
} // namespace tiny_lsm
