#ifndef _TINY_LSM_BLOCK_BLOCK_H_INCLUDED_
#define _TINY_LSM_BLOCK_BLOCK_H_INCLUDED_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/***
Refer to https://skyzh.github.io/mini-lsm/week1-03-block.html for memory layout

-----------------------------------------------------------------------------
|             Data Section           |      Offset Section |     Extra      |
-----------------------------------------------------------------------------
|Entry#1|Entry#2|...|Entry#N|Offset#1|Offset#2|...|Offset#N|num_of_elements |
-----------------------------------------------------------------------------

---------------------------------------------------------------------
|                           Entry #1 |                          ... |
--------------------------------------------------------------|-----|
|key_len (2B)|key(keylen)|val_len(2B)|val(vallen)|tranc_id(8B)| ... |
---------------------------------------------------------------------

*/

namespace tiny_lsm
{
class BlockIterator;

class Block : public std::enable_shared_from_this<Block>
{
    friend BlockIterator;

private:

    std::vector<uint8_t> m_data;

    std::vector<uint16_t> m_offsets;

    size_t m_capacity;

    struct Entry
    {

        std::string m_key;

        std::string m_value;

        uint64_t m_trancId;
    };

    Entry getEntryAt(size_t offset) const;

    std::string getKeyAt(size_t offset) const;

    std::string getValueAt(size_t offset) const;

    uint64_t getTrancIdAt(size_t offset) const;

    int compareKeyAt(size_t offset, const std::string &target) const;

    // 根据id的可见性调整位置
    int adjustIdxByTrancId(size_t idx, uint64_t trancId);

    bool isSameKey(size_t idx, const std::string &targetKey) const;

public:

    Block() = default;

    Block(size_t capacity);

    // ! 这里的编码函数不包括 hash
    std::vector<uint8_t> encode(bool withHash = true);

    // ! 这里的解码函数可指定切片是否包括 hash
    static std::shared_ptr<Block> decode(const std::vector<uint8_t> &encoded,
                                         bool withHash = true);

    std::string getFirstKey();

    size_t getOffsetAt(size_t idx) const;

    bool addEntry(const std::string &key, const std::string &value,
                  uint64_t trancId, bool forceWrite);

    std::optional<std::string> getValueBinary(const std::string &key,
                                              uint64_t trancId);

    size_t size() const;

    size_t curSize() const;

    bool isEmpty() const;

    std::optional<size_t> getIdxBinary(const std::string &key,
                                       uint64_t trancId);

    // 按照谓词返回迭代器, 左闭右开
    std::optional<
        std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>>
    getMonotonyPredicateIters(uint64_t trancId,
                              std::function<int(const std::string &)> func);

    BlockIterator begin(uint64_t trancId = 0);

    std::optional<
        std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>>
    itersPreffix(uint64_t trancId, const std::string &preffix);

    BlockIterator end();
};
} // namespace tiny_lsm


#endif
