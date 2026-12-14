#ifndef _TINY_LSM_BLOCK_BLOCK_ITERATOR_H_INCLUDED_
#define _TINY_LSM_BLOCK_BLOCK_ITERATOR_H_INCLUDED_

#include "iterator/iterator.h"
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace tiny_lsm
{
class Block;

class BlockIterator
{

public:

    // 标准迭代器类型定义
    using iterator_category = std::forward_iterator_tag;
    using value_type = std::pair<std::string, std::string>;
    using difference_type = std::ptrdiff_t;
    using pointer = const value_type *;
    using reference = const value_type &;

    // 构造函数
    BlockIterator(std::shared_ptr<Block> b, size_t index, uint64_t trancId,
                  bool keepAllVersions = false);

    BlockIterator(std::shared_ptr<Block> b, const std::string &key,
                  uint64_t trancId, bool keepAllVersions = false);

    // BlockIterator(std::shared_ptr<Block> b, uint64_t tranc_id);
    BlockIterator()
        : block(nullptr)
        , m_currentIndex(0)
        , m_trancId(0)
    {
    } // end iterator

    // 迭代器操作
    pointer operator->() const;

    BlockIterator &operator++();

    BlockIterator operator++(int) = delete;

    bool operator==(const BlockIterator &other) const;

    bool operator!=(const BlockIterator &other) const;

    value_type operator*() const;

    bool isEnd();

    uint64_t getCurTrancId() const;

private:

    void updateCurrent() const;

    // 跳过当前不可见事务的id (如果开启了事务功能)
    void skipByTrancId();

private:

    std::shared_ptr<Block> block; // 指向所属的 Block

    size_t m_currentIndex; // 当前位置的索引

    uint64_t m_trancId; // 当前事务 id

    mutable std::optional<value_type> m_cachedValue; // 缓存当前值

    bool m_keepAllVersions = false;
};
} // namespace tiny_lsm


#endif
