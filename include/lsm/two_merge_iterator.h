#ifndef _TINY_LSM_LSM_TWO_MERGE_ITERATOR_H_INCLUDED_
#define _TINY_LSM_LSM_TWO_MERGE_ITERATOR_H_INCLUDED_

#include "iterator/iterator.h"
#include "sst/sst_iterator.h"

#include <memory>

namespace tiny_lsm
{

class TwoMergeIterator : public BaseIterator
{

private:

    std::shared_ptr<BaseIterator> m_itA;

    std::shared_ptr<BaseIterator> m_itB;

    bool m_chooseA = false;

    mutable std::shared_ptr<value_type> m_current; // 用于存储当前元素

    uint64_t m_maxTrancId = 0;

    bool m_keepAllVersions = false;

    void updateCurrent() const;

public:

    TwoMergeIterator();

    TwoMergeIterator(std::shared_ptr<BaseIterator> itA,
                     std::shared_ptr<BaseIterator> itB, uint64_t maxTrancId,
                     bool keepAllVersions = false);

    bool chooseItA();

    // 跳过当前不可见事务的id (如果开启了事务功能)
    void skipByTrancId();

    void skipItB();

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
