#ifndef _TINY_LSM_ITERATOR_ITERATOR_H_INCLUDED_
#define _TINY_LSM_ITERATOR_ITERATOR_H_INCLUDED_

#include <cstdint>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <utility>

namespace tiny_lsm
{

enum class IteratorType
{
    SKIP_LIST_ITERATOR,
    MEM_TABLE_ITERATOR,
    SST_ITERATOR,
    HEAP_ITERATOR,
    TWO_MERGE_ITERATOR,
    CONCACT_ITERATOR,
    LEVEL_ITERATOR,
};

class BaseIterator
{

public:

    using value_type = std::pair<std::string, std::string>;
    using pointer = value_type *;
    using reference = value_type &;

    virtual BaseIterator &operator++() = 0;

    virtual bool operator==(const BaseIterator &other) const = 0;

    virtual bool operator!=(const BaseIterator &other) const = 0;

    virtual value_type operator*() const = 0;

    virtual IteratorType getType() const = 0;

    virtual uint64_t getTrancId() const = 0;

    virtual bool isEnd() const = 0;

    virtual bool isValid() const = 0;
};

class SstIterator;

// *************************** SearchItem ***************************
struct SearchItem
{

    std::string m_key;

    std::string m_value;

    uint64_t m_trancId;

    int m_idx;

    int m_level; // 来自sst的level

    SearchItem() = default;

    SearchItem(std::string k, std::string v, int i, int l, uint64_t trancId)
        : m_key(std::move(k))
        , m_value(std::move(v))
        , m_idx(i)
        , m_level(l)
        , m_trancId(trancId)
    {
    }
};

bool operator<(const SearchItem &a, const SearchItem &b);
bool operator>(const SearchItem &a, const SearchItem &b);
bool operator==(const SearchItem &a, const SearchItem &b);

// *************************** HeapIterator ***************************
class HeapIterator : public BaseIterator
{
    friend class SstIterator;

public:

    HeapIterator(bool skipDelete = true, bool keepAllVersions = false);

    HeapIterator(std::vector<SearchItem> itemVec, uint64_t maxTrancId,
                 bool skipDelete = true, bool keepAllVersions = false);

    pointer operator->() const;

    virtual value_type operator*() const override;

    BaseIterator &operator++() override;

    BaseIterator operator++(int) = delete;

    virtual bool operator==(const BaseIterator &other) const override;

    virtual bool operator!=(const BaseIterator &other) const override;

    virtual IteratorType getType() const override;

    virtual uint64_t getTrancId() const override;

    virtual bool isEnd() const override;

    virtual bool isValid() const override;

private:

    bool topValueLegal() const;

    // 跳过当前不可见事务的id (如果开启了事务功能)
    void skipByTrancId();

    void updateCurrent() const;

private:

    std::priority_queue<SearchItem, std::vector<SearchItem>,
                        std::greater<SearchItem>>
        m_items;

    mutable std::shared_ptr<value_type> m_current; // 用于存储当前元素

    uint64_t m_maxTrancId = 0;

    bool m_skipDelete;

    bool m_keepAllVersions = false;
};
} // namespace tiny_lsm


#endif
