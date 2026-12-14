#ifndef _TINY_LSM_SST_CONCACT_ITERATOR_H_INCLUDED_
#define _TINY_LSM_SST_CONCACT_ITERATOR_H_INCLUDED_

#include "sst.h"
#include "sst_iterator.h"
#include <memory>
#include <vector>

namespace tiny_lsm
{
class ConcactIterator : public BaseIterator
{

private:

    SstIterator m_curIter;

    size_t m_curIdx; // 不是真实的sst_id, 而是在需要连接的sst数组中的索引

    std::vector<std::shared_ptr<SST>> m_ssts;

    uint64_t m_maxTrancId;

    bool m_keepAllVersions = false;

public:

    ConcactIterator(std::vector<std::shared_ptr<SST>> ssts, uint64_t trancId,
                    bool keepAllVersions = false);

    std::string key();

    std::string value();

    virtual BaseIterator &operator++() override;

    virtual bool operator==(const BaseIterator &other) const override;

    virtual bool operator!=(const BaseIterator &other) const override;

    virtual value_type operator*() const override;

    virtual IteratorType getType() const override;

    virtual uint64_t getTrancId() const override;

    virtual bool isEnd() const override;

    virtual bool isValid() const override;

    pointer operator->() const;
};
} // namespace tiny_lsm


#endif
