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
        if (m_current) m_current = m_current->m_forward[0];
        return *this;
    }

    bool SkipListIterator::operator==(const BaseIterator &other) const
    {
        if (IteratorType::SKIP_LIST_ITERATOR != other.getType()) return false;
        auto *iterator = dynamic_cast<const SkipListIterator *>(&other);
        return iterator && m_current == iterator->m_current;
    }

    bool SkipListIterator::operator!=(const BaseIterator &other) const
    {
        return !(*this == other);
    }

    SkipListIterator::value_type SkipListIterator::operator*() const
    {
        if (!m_current) throw std::out_of_range("Iterator out of range");
        return {m_current->m_key, m_current->m_value};
    }

    IteratorType SkipListIterator::getType() const
    {
        return IteratorType::SKIP_LIST_ITERATOR;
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
        int level = 1;
        // 限制最大层数的同时，生成一个 0 或 1，结果为 1 时晋升一层，为 0 时停止。m_gen 是随机数引擎，m_dis01 负责把结果均匀分布到 0 和 1。
        while (level < m_maxLevel && 1 == m_dis01(m_gen)) ++level;
        return level;
    }

    // 插入或更新键值对
    void SkipList::put(const std::string &key, const std::string &value,
                       uint64_t trancId)
    {
        spdlog::trace("SkipList--put({}, {}, {})", key, value, trancId);

        // update[level] 记录目标在该层的前驱；尚未使用的高层以前哨节点为前驱。
        std::vector<std::shared_ptr<SkipListNode>> update(m_maxLevel, m_head);
        auto current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            while (auto next = current->m_forward[level])
            {
                // key 升序，同 key 按照事务 ID 降序。
                if (next->m_key > key || (next->m_key == key && next->m_trancId <= trancId)) break;

                current = next;
            }

            update[level] = current;
        }

        // 同时最底层检查 key 是否已存在，最底层的下一个节点即是目标位置。
        auto existing = update[0]->m_forward[0];
        // 同 key、同事务 ID 只更新 value。
        if (existing && existing->m_key == key && existing->m_trancId == trancId)
        {
            // 分别减去旧长度、加上新长度，避免无符号长度相减时下溢。
            m_sizeBytes -= existing->m_value.size();
            existing->m_value = value;
            m_sizeBytes += existing->m_value.size();
            return;
        }

        // 将新节点接入它参与的每一层，并同步维护后继节点的反向指针。
        int nodeLevel = randomLevel();
        auto node = std::make_shared<SkipListNode>(key, value, nodeLevel, trancId);
        for (int level = 0; level < nodeLevel; ++level)
        {
            auto successor = update[level]->m_forward[level];
            node->m_forward[level] = successor;
            node->setBackward(level, update[level]);
            if (successor) successor->setBackward(level, node);

            update[level]->m_forward[level] = node;
        }

        // 如果节点创建了新的最高层，扩大当前高度。
        if (nodeLevel > m_currentLevel) m_currentLevel = nodeLevel;

        // 统计逻辑数据大小，不计节点及指针数组的额外开销。
        m_sizeBytes += key.size() + value.size() + sizeof(uint64_t);
    }

    // 查找键值对
    SkipListIterator SkipList::get(const std::string &key, uint64_t trancId)
    {
        spdlog::trace("SkipList--get({}) called", key);

        // 从高层快速跳过不可能的结果；下降时保留位置，在低层继续细查。节点出现在某一层时，也一定出现在其下方的所有层。
        auto current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            // 跳过更小的 key，以及同 key 中对当前事务不可见的较新版本。
            while (auto next = current->m_forward[level])
            {
                if (next->m_key < key || (next->m_key == key && trancId != 0 && next->m_trancId > trancId))
                {
                    current = next;
                }
                else
                {
                    break;
                }
            }
        }

        // 底层的下一个节点是第一个可见候选；key 不匹配则说明不存在。
        auto candidate = current->m_forward[0];

        if (candidate && candidate->m_key == key)
        {
            return SkipListIterator(candidate);
        }
        else
        {
            return SkipListIterator{};
        }
    }

    // 删除键值对
    // ! 这里的 remove 是跳表本身真实的 remove,  lsm 应该使用 put 空值表示删除,
    // ! 这里只是为了实现完整的 SkipList 不会真正被上层调用
    void SkipList::remove(const std::string &key)
    {
        // 记录各层第一个 key 不小于目标 key 的节点的前驱。
        std::vector<std::shared_ptr<SkipListNode>> update(m_maxLevel, m_head);
        auto current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            while (current->m_forward[level] && current->m_forward[level]->m_key < key) current = current->m_forward[level];

            update[level] = current;
        }

        // 同一 key 的版本在底层连续排列，逐个删除所有版本。
        auto node = update[0]->m_forward[0];
        while (node && node->m_key == key)
        {
            for (size_t level = 0; level < node->m_forward.size(); ++level)
            {
                auto successor = node->m_forward[level];
                update[level]->m_forward[level] = successor;
                if (successor) successor->setBackward(level, update[level]);
            }

            m_sizeBytes -= node->m_key.size() + node->m_value.size() + sizeof(uint64_t);
            node = update[0]->m_forward[0];
        }

        // 顶层为空时降低高度，但始终保留最底层。例如删除一个结点以后，后面没有编号 2 层以上的结点了，那么 m_head->m_forward[2] 就为空指针。
        while (m_currentLevel > 1 && !m_head->m_forward[m_currentLevel - 1]) --m_currentLevel;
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

    // beginPreffix() 和 endPreffix() 是强相关的一组函数，例如键依次为 apple、apricot、banana 时，查询前缀 ap 时，区间从 apple 开始，到 banana 之前结束，即 beginPreffix -> apple，endPreffix -> banana。

    // 找到前缀的起始位置
    // 返回第一个前缀匹配或者大于前缀的迭代器
    SkipListIterator SkipList::beginPreffix(const std::string &preffix)
    {
        // 从最高层向右跳过小于前缀的键；不能再前进时下降一层细查。
        auto current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            while (current->m_forward[level] && current->m_forward[level]->m_key < preffix) current = current->m_forward[level];
        }
        // 最底层的后继是第一个 >= preffix 的键，也可能是空迭代器。
        return SkipListIterator(current->m_forward[0]);
    }

    // 找到前缀的终结位置
    SkipListIterator SkipList::endPreffix(const std::string &prefix)
    {
        auto current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            // 比较 key 的前 prefix.size() 个字符：负值表示在前缀之前，零表示匹配前缀。两者都跳过，直到遇到匹配区间之后的键。
            while (current->m_forward[level] && current->m_forward[level]->m_key.compare(0, prefix.size(), prefix) <= 0) current = current->m_forward[level];
        }
        // 后继是匹配区间的开区间终点；没有后继时返回 end()。
        return SkipListIterator(current->m_forward[0]);
    }

    // ? 这里单调谓词的含义是, 整个数据库只会有一段连续区间满足此谓词
    // ? 例如之前特化的前缀查询，以及后续可能的范围查询，都可以转化为谓词查询
    // ? 返回满足谓词的左闭右开区间 [begin, end)
    // ? 如果不存在, 返回 nullopt
    // ? 谓词作用于key, 且保证满足谓词的结果只在一段连续的区间内, 例如前缀匹配的谓词
    // ? predicate返回值:
    // ?   0: 满足谓词
    // ?   >0: 不满足谓词, 需要向右移动
    // ?   <0: 不满足谓词, 需要向左移动
    // ! Skiplist 中的谓词查询不会进行事务id的判断, 需要上层自己进行判断
    std::optional<std::pair<SkipListIterator, SkipListIterator>>
    SkipList::itersMonotonyPredicate(std::function<int(const std::string &)> predicate)
    {
        // 谓词结果按 key 顺序依次为正、零、负。先跳过正值区间，从高层向右查找，无法继续时下降一层，找到匹配区间的前驱。
        auto current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            while (current->m_forward[level] && predicate(current->m_forward[level]->m_key) > 0) current = current->m_forward[level];
        }

        auto first = current->m_forward[0];
        // 后继不存在或已进入负值区间，说明没有匹配的键。
        if (!first || 0 != predicate(first->m_key)) return std::nullopt;

        // 再从头结点查找右边界：跳过正值和零值，停在第一个负值之前。从头开始可使用所有层，避免从低层匹配节点逐个向后遍历。
        current = m_head;
        for (int level = m_currentLevel - 1; level >= 0; --level)
        {
            while (current->m_forward[level] && predicate(current->m_forward[level]->m_key) >= 0) current = current->m_forward[level];
        }


        // 右边界指向第一个不匹配的后继；没有后继时即为 end()。
        return std::make_pair(SkipListIterator(first), SkipListIterator(current->m_forward[0]));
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
