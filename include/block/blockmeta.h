#ifndef _TINY_LSM_BLOCK_BLOCKMETA_H_INCLUDED_
#define _TINY_LSM_BLOCK_BLOCKMETA_H_INCLUDED_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/**
 * SST文件的结构, 参考自 https://skyzh.github.io/mini-lsm/week1-04-sst.html
 * -------------------------------------------------------------------------------------------
 * |         Block Section         |          Meta Section         | Extra |
 * -------------------------------------------------------------------------------------------
 * | data block | ... | data block |            metadata           | meta block
 offset (32) |
 * -------------------------------------------------------------------------------------------

 * 其中, metadata 是一个数组加上一些描述信息, 数组每个元素由一个 BlockMeta
 编码形成 MetaEntry, MetaEntry 结构如下:
 * --------------------------------------------------------------------------------------------------------------
 * | offset (32) | first_key_len (16) | first_key (first_key_len) |
 last_key_len(16) | last_key (last_key_len) |
 * --------------------------------------------------------------------------------------------------------------

 * Meta Section 的结构如下:
 * --------------------------------------------------------------------------------------------------------------
 * | num_entries (32) | MetaEntry | ... | MetaEntry | Hash (32) |
 * --------------------------------------------------------------------------------------------------------------
 * 其中, num_entries 表示 metadata 数组的长度, Hash 是 metadata
 数组的哈希值(只包括数组部分, 不包括 num_entries ), 用于校验 metadata 的完整性
 */

namespace tiny_lsm
{
class BlockMeta
{
    friend class BlockMetaTest;

public:

    size_t m_offset; // 块在文件中的偏移量

    std::string m_firstKey; // 块的第一个key

    std::string m_lastKey; // 块的最后一个key

    static void encodeMetaToSlice(std::vector<BlockMeta> &metaEntries,
                                  std::vector<uint8_t> &metadata);

    static std::vector<BlockMeta>
    decodeMetaFromSlice(const std::vector<uint8_t> &metadata);

    BlockMeta();

    BlockMeta(size_t offset, const std::string &firstKey,
              const std::string &lastKey);
};
} // namespace tiny_lsm


#endif
