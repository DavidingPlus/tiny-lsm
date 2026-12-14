#include "iterator/iterator.h"
#include <tuple>
#include <vector>

namespace tiny_lsm
{

// *************************** SearchItem ***************************
bool operator<(const SearchItem &a, const SearchItem &b)
{
    // TODO: Lab2.2 实现比较规则
    return true;
}

bool operator>(const SearchItem &a, const SearchItem &b)
{
    // TODO: Lab2.2 实现比较规则
    return true;
}

bool operator==(const SearchItem &a, const SearchItem &b)
{
    // TODO: Lab2.2 实现比较规则
    return true;
}

// *************************** HeapIterator ***************************
HeapIterator::HeapIterator(bool skipDelete, bool keepAllVersions)
{
    // 默认构造函数
    // TODO: Lab2.2 实现 HeapIterator 构造函数
}

HeapIterator::HeapIterator(std::vector<SearchItem> itemVec,
                           uint64_t maxTrancId, bool skipDelete,
                           bool keepAllVersions)
    : m_maxTrancId(maxTrancId)
    , m_skipDelete(skipDelete)
    , m_keepAllVersions(keepAllVersions)
{
    // TODO: Lab2.2 实现 HeapIterator 构造函数
}

HeapIterator::pointer HeapIterator::operator->() const
{
    // TODO: Lab2.2 实现 -> 重载
    return nullptr;
}

HeapIterator::value_type HeapIterator::operator*() const
{
    // TODO: Lab2.2 实现 * 重载
    return {};
}

BaseIterator &HeapIterator::operator++()
{
    // TODO: Lab2.2 实现 ++ 重载
    return *this;
}

bool HeapIterator::operator==(const BaseIterator &other) const
{
    // TODO: Lab2.2 实现 == 重载
    return true;
}

bool HeapIterator::operator!=(const BaseIterator &other) const
{
    // TODO: Lab2.2 实现 != 重载
    return true;
}

bool HeapIterator::topValueLegal() const
{
    // TODO: Lab2.2 判断顶部元素是否合法
    // ? 被删除的值是不合法
    // ? 不允许访问的事务创建或更改的键值对不合法(暂时忽略)
    return true;
}

void HeapIterator::skipByTrancId()
{
    // TODO: Lab2.2 后续的Lab实现, 只是作为标记提醒
}

bool HeapIterator::isEnd() const
{
    return m_items.empty();
}

bool HeapIterator::isValid() const
{
    return !m_items.empty();
}

void HeapIterator::updateCurrent() const
{
    // current 缓存了当前键值对的值, 你实现 -> 重载时可能需要
    // TODO: Lab2.2 更新当前缓存值
}

IteratorType HeapIterator::getType() const
{
    return IteratorType::HEAP_ITERATOR;
}

uint64_t HeapIterator::getTrancId() const
{
    if (m_keepAllVersions && !m_items.empty())
    {
        return m_items.top().m_trancId;
    }
    return m_maxTrancId;
}
} // namespace tiny_lsm
