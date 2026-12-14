#include "lsm/level_iterator.h"
#include "lsm/engine.h"
#include "sst/concact_iterator.h"
#include "sst/sst.h"
#include <memory>
#include <shared_mutex>
#include <string>

// TODO: 需要进行单元测试
namespace tiny_lsm
{
LevelIterator::LevelIterator(std::shared_ptr<LSMEngine> engine,
                             uint64_t maxTrancId)
    : m_engine(engine)
    , m_maxTrancId(maxTrancId)
    , m_rlock(m_engine->m_sstsMtx)
{
    // 成员变量获取sst读锁

    // 1. 获取内存部分迭代器
    // TODO: 这里最好修改 memtable.begin 使其返回一个指针, 避免多余的内存拷贝
    auto memIter = m_engine->m_memtable.begin(m_maxTrancId);
    std::shared_ptr<HeapIterator> memIterPtr = std::make_shared<HeapIterator>();
    *memIterPtr = memIter;
    m_iterVec.push_back(memIterPtr);

    // 2. 获取 L0 层的迭代器
    std::vector<SearchItem> itemVec;
    for (auto &sstId : m_engine->m_levelSstIds[0])
    {
        auto sst = m_engine->m_ssts[sstId];
        for (auto iter = sst->begin(m_maxTrancId);
             iter.isValid() && iter != sst->end(); ++iter)
        {
            // 这里越新的sst的idx越大, 我们需要让新的sst优先在堆顶
            // 让新的sst(拥有更大的idx)排序在前面, 反转符号就行了
            if (m_maxTrancId != 0 && iter.getTrancId() > m_maxTrancId)
            {
                // 如果开启了事务, 比当前事务 id 更大的记录是不可见的
                continue;
            }
            itemVec.emplace_back(iter.key(), iter.value(), -sstId, 0,
                                 iter.getTrancId());
        }
    }
    std::shared_ptr<HeapIterator> l0IterPtr =
        std::make_shared<HeapIterator>(itemVec, maxTrancId);
    m_iterVec.push_back(l0IterPtr);

    // 3. 获取其他层的迭代器
    for (auto &[level, sstIdList] : m_engine->m_levelSstIds)
    {
        if (level == 0)
        {
            continue;
        }
        std::vector<std::shared_ptr<SST>> ssts;
        for (auto sstId : sstIdList)
        {
            auto sst = m_engine->m_ssts[sstId];
            ssts.push_back(sst);
        }
        std::shared_ptr<ConcactIterator> levelIIter =
            std::make_shared<ConcactIterator>(ssts, maxTrancId);
        m_iterVec.push_back(levelIIter);
    }

    while (!isEnd())
    {
        auto [minIdx, _] = getMinKeyIdx();
        m_curIdx = minIdx;
        updateCurrent();
        auto cachedKv = *m_cachedValue;
        if (cachedKv.second.size() == 0)
        {
            // 如果当前值为空, 说明当前key已经被删除了
            // 需要跳过这个key
            skipKey(m_cachedValue->first);
            continue;
        }
        else
        {
            // 找到一个合法的键值对, 跳出循环
            break;
        }
    }
}

std::pair<size_t, std::string> LevelIterator::getMinKeyIdx() const
{
    size_t minIdx = 0;
    std::string minKey = "";
    for (size_t i = 0; i < m_iterVec.size(); ++i)
    {
        if (!m_iterVec[i]->isValid())
        {
            // 如果当前迭代器无效, 则跳过
            continue;
        }
        else if (minKey == "")
        {
            // 第一次初始化
            minKey = (**m_iterVec[i]).first;
            minIdx = i;
        }
        else if ((**m_iterVec[i]).first < (**m_iterVec[minIdx]).first)
        {
            // 更新最小key和索引
            minKey = (**m_iterVec[i]).first;
            minIdx = i;
        }
        else if ((**m_iterVec[i]).first == minKey)
        {
            // key相同时, 事务id大的排前面
            if (m_maxTrancId != 0)
            {
                if ((*m_iterVec[i]).getTrancId() >
                    (*m_iterVec[minIdx]).getTrancId())
                {
                    minIdx = i;
                }
            }
        }
    }
    return std::make_pair(minIdx, minKey);
}

void LevelIterator::skipKey(const std::string &key)
{
    for (size_t i = 0; i < m_iterVec.size(); ++i)
    {
        while ((*m_iterVec[i]).isValid() && (**m_iterVec[i]).first == key)
        {
            // 如果找到当前key, 则跳过这个key
            ++(*m_iterVec[i]);
        }
    }
}

void LevelIterator::updateCurrent() const
{
    if (!(*m_iterVec[m_curIdx]).isValid())
    {
        throw std::runtime_error("Level_Iterator is invalid");
    }
    // Ensure cached_value points to the correct value_type
    auto curKv = *(*m_iterVec[m_curIdx]);
    m_cachedValue = std::make_optional<value_type>(curKv.first, curKv.second);
}

BaseIterator &LevelIterator::operator++()
{
    // 先跳过和当前 key 相同的部分
    skipKey(m_cachedValue->first);

    // 重新选择key最小的迭代器
    while (!isEnd())
    {
        auto [minIdx, _] = getMinKeyIdx();
        m_curIdx = minIdx;
        updateCurrent();
        if (m_cachedValue->second.size() == 0)
        {
            // 如果当前值为空, 说明当前key已经被删除了
            // 需要跳过这个key
            skipKey(m_cachedValue->first);
            continue;
        }
        else
        {
            // 找到一个合法的键值对, 跳出循环
            break;
        }
    }
    return *this;
}

bool LevelIterator::operator==(const BaseIterator &other) const
{
    if (other.getType() != IteratorType::LEVEL_ITERATOR)
    {
        return false;
    }
    if (other.isValid() && isValid())
    {
        return (*other).first == m_cachedValue->first &&
               (*other).second == m_cachedValue->second;
    }
    if (!other.isValid() && !isValid())
    {
        return true;
    }
    return false;
}

bool LevelIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

BaseIterator::value_type LevelIterator::operator*() const
{
    if (!m_cachedValue.has_value())
    {
        throw std::runtime_error("Level_Iterator is invalid");
    }
    return *m_cachedValue;
}

IteratorType LevelIterator::getType() const
{
    return IteratorType::LEVEL_ITERATOR;
}

uint64_t LevelIterator::getTrancId() const
{
    return m_maxTrancId;
}

bool LevelIterator::isEnd() const
{
    for (auto &iter : m_iterVec)
    {
        if ((*iter).isValid())
        {
            return false;
        }
    }
    return true;
}

bool LevelIterator::isValid() const
{
    return !isEnd();
}

BaseIterator::pointer LevelIterator::operator->() const
{
    updateCurrent();
    return &(*m_cachedValue);
}
} // namespace tiny_lsm
