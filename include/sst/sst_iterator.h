#ifndef _TINY_LSM_SST_SST_ITERATOR_H_INCLUDED_
#define _TINY_LSM_SST_SST_ITERATOR_H_INCLUDED_
#include "block/block_iterator.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace tiny_lsm
{

class SstIterator;
class SST;

std::optional<std::pair<SstIterator, SstIterator>>
sstItersMonotonyPredicate(std::shared_ptr<SST> sst, uint64_t trancId,
                          std::function<int(const std::string &)> predicate);

class SstIterator : public BaseIterator
{
    friend std::optional<std::pair<SstIterator, SstIterator>>
    sstItersMonotonyPredicate(
        std::shared_ptr<SST> sst, uint64_t trancId,
        std::function<int(const std::string &)> predicate);

    friend SST;

private:

    std::shared_ptr<SST> m_sst;

    int64_t m_blockIdx;

    uint64_t m_maxTrancId;

    std::shared_ptr<BlockIterator> m_blockIt;

    mutable std::optional<value_type> m_cachedValue; // 缓存当前值

    bool m_keepAllVersions = false;

    void updateCurrent() const;

    void setBlockIdx(size_t idx);

    void setBlockIt(std::shared_ptr<BlockIterator> it);

public:

    // 创建迭代器, 并移动到第一个key
    SstIterator(std::shared_ptr<SST> sst, uint64_t trancId,
                bool keepAllVersions = false);

    // 创建迭代器, 并移动到第指定key
    SstIterator(std::shared_ptr<SST> sst, const std::string &key,
                uint64_t trancId, bool keepAllVersions = false);

    // 创建迭代器, 并移动到第指定前缀的首端或者尾端
    static std::optional<std::pair<SstIterator, SstIterator>>
    itersMonotonyPredicate(std::shared_ptr<SST> sst, uint64_t trancId,
                           std::function<bool(const std::string &)> predicate);

    void seekFirst();

    void seek(const std::string &key);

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

    uint64_t getCurTrancId() const;

    static std::pair<HeapIterator, HeapIterator>
    mergeSstIterator(std::vector<SstIterator> iterVec, uint64_t trancId,
                     bool keepAllVersions = false);
};
} // namespace tiny_lsm


#endif
