#ifndef _TINY_LSM_SST_SST_H_INCLUDED_
#define _TINY_LSM_SST_SST_H_INCLUDED_

#include "block/block.h"
#include "block/block_cache.h"
#include "block/blockmeta.h"
#include "utils/bloom_filter.h"
#include "utils/files.h"
#include "vlog/vlog.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tiny_lsm
{

class SstIterator;

/**
 * SST文件的结构, 参考自 https://skyzh.github.io/mini-lsm/week1-04-sst.html
 * ------------------------------------------------------------------------
 * |         Block Section         |  Meta Section | Extra                |
 * ------------------------------------------------------------------------
 * | data block | ... | data block |    metadata   | metadata offset (32) |
 * ------------------------------------------------------------------------
 *
 * 其中, metadata 是一个数组加上一些描述信息, 数组每个元素由一个 BlockMeta
 * 编码形成 MetaEntry, MetaEntry 结构如下:
 * ---------------------------------------------------------------------------------------------------
 * | offset(32) | 1st_key_len(16) | 1st_key(1st_key_len) | last_key_len(16) |
 * last_key(last_key_len) |
 * ---------------------------------------------------------------------------------------------------
 *
 * Meta Section 的结构如下:
 * ---------------------------------------------------------------
 * | num_entries (32) | MetaEntry | ... | MetaEntry | Hash (32) |
 * ---------------------------------------------------------------
 * 其中, num_entries 表示 metadata 数组的长度, Hash 是 metadata
 * 数组的哈希值(只包括数组部分, 不包括 num_entries ), 用于校验 metadata 的完整性
 *
 * Footer layout (old, 24 bytes):
 *   [meta_offset : uint32]  @ size-24
 *   [bloom_offset: uint32]  @ size-20
 *   [min_tranc_id: uint64]  @ size-16
 *   [max_tranc_id: uint64]  @ size-8
 *
 * Footer layout (WiscKey, 26 bytes):
 *   [meta_offset : uint32]  @ size-26
 *   [bloom_offset: uint32]  @ size-22
 *   [min_tranc_id: uint64]  @ size-18
 *   [max_tranc_id: uint64]  @ size-10
 *   [storage_mode: uint8 ]  @ size-2   (0=inline, 1=WiscKey)
 *   [magic       : uint8 ]  @ size-1   (0x4B constant)
 */

class SST : public std::enable_shared_from_this<SST>
{
    friend class SSTBuilder;
    friend std::optional<std::pair<SstIterator, SstIterator>>
    sstItersMonotonyPredicate(
        std::shared_ptr<SST> sst, uint64_t trancId,
        std::function<int(const std::string &)> predicate);

private:

    FileObj m_file;

    std::vector<BlockMeta> m_metaEntries;

    uint32_t m_bloomOffset;

    uint32_t m_metaBlockOffset;

    size_t m_sstId;

    std::string m_firstKey;

    std::string m_lastKey;

    std::shared_ptr<BloomFilter> m_bloomFilter;

    std::shared_ptr<BlockCache> m_blockCache;

    uint64_t m_minTrancId = UINT64_MAX;

    uint64_t m_maxTrancId = 0;

    // WiscKey fields
    uint8_t m_storageMode = 0; // 0=inline, 1=WiscKey

    std::shared_ptr<VLog> m_vlog;

public:

    // 从文件中打开sst (vlog defaults to nullptr for backward compat)
    static std::shared_ptr<SST> open(size_t sstId, FileObj file,
                                     std::shared_ptr<BlockCache> blockCache,
                                     std::shared_ptr<VLog> vlog = nullptr);

    void delSst();

    // 根据索引读取block
    std::shared_ptr<Block> readBlock(int64_t blockIdx);

    // 找到key所在的block的idx
    int64_t findBlockIdx(const std::string &key);

    // 根据key返回迭代器
    SstIterator get(const std::string &key, uint64_t trancId);

    // 返回sst中block的数量
    size_t numBlocks() const;

    // 返回sst的首key
    std::string getFirstKey() const;

    // 返回sst的尾key
    std::string getLastKey() const;

    // 返回sst的大小
    size_t sstSize() const;

    // 返回sst的id
    size_t getSstId() const;

    // Resolve a raw block value: if WiscKey, dereference the vlog pointer
    std::string resolveValue(const std::string &rawValue) const;

    // Returns true if this SST uses WiscKey value separation
    bool isWisckey() const;

    std::optional<std::pair<SstIterator, SstIterator>>
    itersMonotonyPredicate(std::function<bool(const std::string &)> predicate);

    SstIterator begin(uint64_t trancId, bool keepAllVersions = false);

    SstIterator end();

    std::pair<uint64_t, uint64_t> getTrancIdRange() const;
};

class SSTBuilder
{

private:

    Block block;

    std::string m_firstKey;

    std::string m_lastKey;

    std::vector<BlockMeta> m_metaEntries;

    std::vector<uint8_t> m_data;

    size_t m_blockSize;

    std::shared_ptr<BloomFilter> m_bloomFilter;

    uint64_t m_minTrancId = UINT64_MAX;

    uint64_t m_maxTrancId = 0;

    // WiscKey fields
    uint8_t m_storageMode = 0;

    std::shared_ptr<VLog> m_vlog;

    size_t m_wisckeyThreshold = 0;

public:

    // 创建一个sst构建器, 指定目标block的大小 (inline mode)
    SSTBuilder(size_t blockSize, bool hasBloom);

    // WiscKey constructor: values larger than wisckey_threshold go to vlog
    SSTBuilder(size_t blockSize, bool hasBloom,
               std::shared_ptr<VLog> vlog, size_t wisckeyThreshold);

    // 添加一个key-value对
    void add(const std::string &key, const std::string &value, uint64_t trancId);

    // 估计sst的大小
    size_t estimatedSize() const;

    // 实际的大小（也就是 已经放进的大小和未放进去的data大小）
    size_t realSize() const;

    // 完成当前block的构建, 即将block写入data, 并创建新的block
    void finishBlock();

    // 构建sst, 将sst写入文件并返回SST描述类
    std::shared_ptr<SST> build(size_t sstId, const std::string &path,
                               std::shared_ptr<BlockCache> blockCache);
};
} // namespace tiny_lsm


#endif
