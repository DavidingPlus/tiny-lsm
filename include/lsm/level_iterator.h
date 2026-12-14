#ifndef _TINY_LSM_LSM_LEVEL_ITERATOR_H_INCLUDED_
#define _TINY_LSM_LSM_LEVEL_ITERATOR_H_INCLUDED_
#include "iterator/iterator.h"
#include <memory>
#include <optional>
#include <shared_mutex>

namespace tiny_lsm
{
class LSMEngine;

class LevelIterator : public BaseIterator
{

public:

    LevelIterator() = default;

    LevelIterator(std::shared_ptr<LSMEngine> engine_, uint64_t maxTrancId);

    virtual BaseIterator &operator++() override;

    virtual bool operator==(const BaseIterator &other) const override;

    virtual bool operator!=(const BaseIterator &other) const override;

    virtual value_type operator*() const override;

    virtual IteratorType getType() const override;

    virtual uint64_t getTrancId() const override;

    virtual bool isEnd() const override;

    virtual bool isValid() const override;

    BaseIterator::pointer operator->() const;

private:

    std::shared_ptr<LSMEngine> m_engine;

    std::vector<std::shared_ptr<BaseIterator>> m_iterVec;

    size_t m_curIdx;

    uint64_t m_maxTrancId;

    mutable std::optional<value_type> m_cachedValue; // 缓存当前值

    std::shared_lock<std::shared_mutex> m_rlock;

private:

    void updateCurrent() const;

    std::pair<size_t, std::string> getMinKeyIdx() const;

    void skipKey(const std::string &key);
};
} // namespace tiny_lsm


#endif
