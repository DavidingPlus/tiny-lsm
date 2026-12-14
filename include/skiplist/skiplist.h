#ifndef _TINY_LSM_SKIPLIST_SKIPLIST_H_
#define _TINY_LSM_SKIPLIST_SKIPLIST_H_

#include "iterator/iterator.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <shared_mutex>
#include <string>
#include <sys/types.h>
#include <tuple>
#include <utility>
#include <vector>


namespace tiny_lsm
{

    // 跳表的直观详细结构见 skiplist.svg。

    // ************************ SkipListNode ************************
    struct SkipListNode
    {

        std::string m_key; // 节点存储的键

        std::string m_value; // 节点存储的值

        uint64_t m_trancId; // 事务 id

        // 每个 SkipListNode 在 SkipList 的角度可能位于不同的层次，例如 skiplist.svg 图中的 20 同时位于层级 0 1 2，因此对 SkipNode 的语义而言，需要维护各个层次的前驱和后继结点。

        std::vector<std::shared_ptr<SkipListNode>>
            m_forward; // m_forward[i] 指向当前节点在第 i 层的下一个节点。

        std::vector<std::weak_ptr<SkipListNode>>
            m_backward; // m_backward[i] 指向当前节点在第 i 层的上一个节点。

        SkipListNode(const std::string &k, const std::string &v, int level,
                     uint64_t trancId)
            : m_key(k), m_value(v), m_forward(level, nullptr), m_backward(level, std::weak_ptr<SkipListNode>()), m_trancId(trancId)
        {
        }

        void setBackward(int level, std::shared_ptr<SkipListNode> node)
        {
            m_backward[level] = std::weak_ptr<SkipListNode>(node);
        }

        bool operator==(const SkipListNode &other) const
        {
            return m_key == other.m_key && m_value == other.m_value &&
                   m_trancId == other.m_trancId;
        }

        bool operator!=(const SkipListNode &other) const { return !(*this == other); }

        bool operator<(const SkipListNode &other) const
        {
            if (m_key == other.m_key)
            {
                // key 相等时，trans_id 更大的优先级更高
                return m_trancId > other.m_trancId;
            }
            return m_key < other.m_key;
        }

        bool operator>(const SkipListNode &other) const
        {
            if (m_key == other.m_key)
            {
                // key 相等时，trans_id 更大的优先级更高
                return m_trancId < other.m_trancId;
            }
            return m_key > other.m_key;
        }
    };

    // ************************ SkipListIterator ************************

    class SkipListIterator : public BaseIterator
    {

    public:

        // ! deprecated: 构造函数，接收锁
        // SkipListIterator(std::shared_ptr<SkipListNode> node, std::shared_mutex
        // &mutex)
        //     : current(node),
        //       lock(std::make_shared<std::shared_lock<std::shared_mutex>>(mutex)) {}

        // 构造函数
        SkipListIterator(std::shared_ptr<SkipListNode> node)
            : m_current(node)
        {
        }

        // 空迭代器构造函数
        SkipListIterator()
            : m_current(nullptr), m_lock(nullptr)
        {
        }

        virtual BaseIterator &operator++() override;

        virtual bool operator==(const BaseIterator &other) const override;

        virtual bool operator!=(const BaseIterator &other) const override;

        virtual value_type operator*() const override;

        virtual IteratorType getType() const override;

        virtual bool isEnd() const override;

        virtual bool isValid() const override;

        std::string getKey() const;

        std::string getValue() const;

        uint64_t getTrancId() const override;

    private:

        std::shared_ptr<SkipListNode> m_current;

        std::shared_ptr<std::shared_lock<std::shared_mutex>>
            m_lock; // 持有读锁, 整个迭代器有效期间都持有读锁
    };

    // ************************ SkipList ************************

    class SkipList
    {

    private:

        std::shared_ptr<SkipListNode>
            m_head; // 跳表的头节点，不存储实际数据，用于遍历跳表

        int m_maxLevel; // 跳表的最大层级数，限制跳表的高度

        int m_currentLevel; // 跳表当前的实际层级数，动态变化

        size_t m_sizeBytes = 0; // 跳表当前占用的内存大小（字节数），用于跟踪内存使用
        // std::shared_mutex rw_mutex; // ! 目前看起来这个锁是冗余的, 在上层控制即可,
        // 后续考虑是否需要细粒度的锁

        std::uniform_int_distribution<> m_dis01;

        std::uniform_int_distribution<> m_disLevel;

        std::mt19937 m_gen;

    private:

        // 生成新节点的随机层级数。在插入新节点时，随机决定该节点的高度，即这个节点能够参与多少层链表。
        int randomLevel();

    public:

        SkipList(int maxLvl = 16); // 构造函数，初始化跳表

        ~SkipList()
        {
            // std::unique_lock<std::shared_mutex> lock(rw_mutex);
            // Disconnect all nodes before cleanup to avoid stack overflow in case of
            // deep recursion during shared_ptr destruction
            auto current = m_head;
            while (current && current->m_forward[0])
            {
                auto next = current->m_forward[0];
                // Clear all forward_ pointers of the current node
                for (size_t i = 0; i < current->m_forward.size(); ++i)
                {
                    current->m_forward[i].reset();
                }
                current = next;
            }

            // Finally clear the head
            m_head.reset();
        }

        // 插入或更新键值对
        // 这里不对 tranc_id 进行检查，由上层保证 tranc_id 的合法性
        void put(const std::string &key, const std::string &value, uint64_t trancId);

        // 查找键对应的值
        // 事务 id 为0 表示没有开启事务
        // 否则只能查找事务 id 小于等于 tranc_id 的值
        // 返回值: 如果找到，返回 value 和 tranc_id，否则返回空
        SkipListIterator get(const std::string &key, uint64_t trancId);

        // !!! 这里的 remove 是跳表本身真实的 remove,  lsm 应该使用 put 空值表示删除
        void remove(const std::string &key); // 删除键值对

        // 将跳表数据刷出，返回有序键值对列表
        // value 为 真实 value 和 tranc_id 的二元组
        std::vector<std::tuple<std::string, std::string, uint64_t>> flush();

        size_t getSize();

        void clear(); // 清空跳表，释放内存

        SkipListIterator begin();

        SkipListIterator beginPreffix(const std::string &preffix);

        SkipListIterator end();

        SkipListIterator endPreffix(const std::string &preffix);

        std::optional<std::pair<SkipListIterator, SkipListIterator>>
        itersMonotonyPredicate(std::function<int(const std::string &)> predicate);

        void printSkiplist();
    };
} // namespace tiny_lsm


#endif
