#include "skiplist/skiplist.h"
#include <cstdint>
#include <iostream>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace tiny_lsm
{

    // ************************ SkipListIterator ************************
    BaseIterator &SkipListIterator::operator++()
    {
        // TODO: Lab1.2 任务：实现SkipListIterator的++操作符
        // ? current 是当前节点指针, forward_[0] 是最底层链表的下一个节点
        return *this;
    }

    bool SkipListIterator::operator==(const BaseIterator &other) const
    {
        // TODO: Lab1.2 任务：实现SkipListIterator的==操作符
        // ? 需要先通过 get_type() 判断类型再做 dynamic_cast
        return false;
    }

    bool SkipListIterator::operator!=(const BaseIterator &other) const
    {
        // TODO: Lab1.2 任务：实现SkipListIterator的!=操作符
        return true;
    }

    SkipListIterator::value_type SkipListIterator::operator*() const
    {
        // TODO: Lab1.2 任务：实现SkipListIterator的*操作符
        // ? 若 current 为空需抛出异常
        return {"", ""};
    }

    IteratorType SkipListIterator::getType() const
    {
        // TODO: Lab1.2 任务：实现SkipListIterator的get_type
        // ? 主要是为了熟悉基类的定义和继承关系, 返回 IteratorType::SkipListIterator
        return IteratorType::SKIP_LIST_ITERATOR; // placeholder, 请替换为正确实现
    }

    bool SkipListIterator::isValid() const
    {
        return m_current && !m_current->m_key.empty();
    }

    bool SkipListIterator::isEnd() const
    {
        return m_current == nullptr;
    }

    std::string SkipListIterator::getKey() const
    {
        return m_current->m_key;
    }

    std::string SkipListIterator::getValue() const
    {
        return m_current->m_value;
    }

    uint64_t SkipListIterator::getTrancId() const
    {
        return m_current->m_trancId;
    }

    // ************************ SkipList ************************
    // 构造函数
    SkipList::SkipList(int maxLvl)
        : m_maxLevel(maxLvl), m_currentLevel(1)
    {
        m_head = std::make_shared<SkipListNode>("", "", m_maxLevel, 0);
        m_dis01 = std::uniform_int_distribution<>(0, 1);
        m_disLevel = std::uniform_int_distribution<>(0, (1 << maxLvl) - 1);
        m_gen = std::mt19937(std::random_device()());
    }

    int SkipList::randomLevel()
    {
        // ? 通过"抛硬币"的方式随机生成层数：
        // ? - 每次有50%的概率增加一层
        // ? - 确保层数分布为：第1层100%，第2层50%，第3层25%，以此类推
        // ? - 层数范围限制在[1, max_level]之间，避免浪费内存
        // TODO: Lab1.1 任务：插入时随机为这一次操作确定其最高连接的链表层数
        return 0;
    }

    // 插入或更新键值对
    void SkipList::put(const std::string &key, const std::string &value,
                       uint64_t trancId)
    {
        spdlog::trace("SkipList--put({}, {}, {})", key, value, trancId);

        // TODO: Lab1.1 任务：实现插入或更新键值对
        // ? Hint: 你需要保证不同`Level`的步长从底层到高层逐渐增加
        // ? 你可能需要使用到`random_level`函数以确定层数, 其注释中为你提供一种思路
        // ? tranc_id 为事务id, 直接将其传递到 SkipListNode 的构造函数中即可
        // ? 若key存在且tranc_id相同, 仅更新value; 否则插入新节点
        // ? 注意维护 size_bytes
    }

    // 查找键值对
    SkipListIterator SkipList::get(const std::string &key, uint64_t trancId)
    {
        spdlog::trace("SkipList--get({}) called", key);

        // TODO: Lab1.1 任务：实现查找键值对
        // ? 从最高层开始向下查找, 最终在底层确认 key 是否存在
        // ? 若 tranc_id == 0, 直接比较 key 返回; 否则需满足事务可见性 (tranc_id_ <= tranc_id)
        // TODO: 完成查找后还需要额外实现SkipListIterator中的TODO部分(Lab1.2)
        return SkipListIterator{};
    }

    // 删除键值对
    // ! 这里的 remove 是跳表本身真实的 remove,  lsm 应该使用 put 空值表示删除,
    // ! 这里只是为了实现完整的 SkipList 不会真正被上层调用
    void SkipList::remove(const std::string &key)
    {
        // TODO: Lab1.1 任务：实现删除键值对
        // ? 从最高层开始查找目标节点并更新各层指针
        // ? 注意同时维护 backward_ 指针和 size_bytes
    }

    // 刷盘时可以直接遍历最底层链表
    std::vector<std::tuple<std::string, std::string, uint64_t>> SkipList::flush()
    {
        // std::shared_lock<std::shared_mutex> slock(rw_mutex);
        spdlog::debug("SkipList--flush(): Starting to flush skiplist data");

        std::vector<std::tuple<std::string, std::string, uint64_t>> data;
        auto node = m_head->m_forward[0];
        while (node)
        {
            data.emplace_back(node->m_key, node->m_value, node->m_trancId);
            node = node->m_forward[0];
        }

        spdlog::debug("SkipList--flush(): Flushed {} entries", data.size());

        return data;
    }

    size_t SkipList::getSize()
    {
        // std::shared_lock<std::shared_mutex> slock(rw_mutex);
        return m_sizeBytes;
    }

    // 清空跳表，释放内存
    void SkipList::clear()
    {
        // std::unique_lock<std::shared_mutex> lock(rw_mutex);
        m_head = std::make_shared<SkipListNode>("", "", m_maxLevel, 0);
        m_sizeBytes = 0;
    }

    SkipListIterator SkipList::begin()
    {
        // return SkipListIterator(head->forward[0], rw_mutex);
        return SkipListIterator(m_head->m_forward[0]);
    }

    SkipListIterator SkipList::end()
    {
        return SkipListIterator(); // 使用空构造函数
    }

    // 找到前缀的起始位置
    // 返回第一个前缀匹配或者大于前缀的迭代器
    SkipListIterator SkipList::beginPreffix(const std::string &preffix)
    {
        // TODO: Lab1.3 任务：实现前缀查询的起始位置
        // ? 从最高层开始查找, 找到第一个 key >= preffix 的节点
        return SkipListIterator{};
    }

    // 找到前缀的终结位置
    SkipListIterator SkipList::endPreffix(const std::string &prefix)
    {
        // TODO: Lab1.3 任务：实现前缀查询的终结位置
        // ? 找到第一个 key 不以 prefix 开头的节点作为终结位置
        return SkipListIterator{};
    }

    // ? 这里单调谓词的含义是, 整个数据库只会有一段连续区间满足此谓词
    // ? 例如之前特化的前缀查询，以及后续可能的范围查询，都可以转化为谓词查询
    // ? 返回第一个满足谓词的位置和最后一个满足谓词的迭代器
    // ? 如果不存在, 返回 nullopt
    // ? 谓词作用于key, 且保证满足谓词的结果只在一段连续的区间内, 例如前缀匹配的谓词
    // ? predicate返回值:
    // ?   0: 满足谓词
    // ?   >0: 不满足谓词, 需要向右移动
    // ?   <0: 不满足谓词, 需要向左移动
    // ! Skiplist 中的谓词查询不会进行事务id的判断, 需要上层自己进行判断
    std::optional<std::pair<SkipListIterator, SkipListIterator>>
    SkipList::itersMonotonyPredicate(
        std::function<int(const std::string &)> predicate)
    {
        // TODO: Lab1.3 任务：实现谓词查询
        // ? 分两步: 1. 利用多层跳表快速找到谓词满足区间内的一个节点
        // ?         2. 分别向前/向后扩展, 利用 backward_ 和 forward_ 确定区间边界
        // ? 注意: 向前查找时需要利用 backward_ 指针从当前节点的最高层开始回溯
        return std::nullopt;
    }

    // ? 打印跳表, 你可以在出错时调用此函数进行调试
    void SkipList::printSkiplist()
    {
        for (int level = 0; level < m_currentLevel; level++)
        {
            std::cout << "Level " << level << ": ";
            auto current = m_head->m_forward[level];
            while (current)
            {
                std::cout << current->m_key;
                current = current->m_forward[level];
                if (current)
                {
                    std::cout << " -> ";
                }
            }
            std::cout << std::endl;
        }
        std::cout << std::endl;
    }
} // namespace tiny_lsm
