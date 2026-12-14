#include "lsm/engine.h"
#include "config/config.h"
#include "sst/sst.h"
#include "sst/sst_iterator.h"
#include "vlog/vlog.h"
#include "block/block_cache.h"
#include "utils/files.h"
#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <vector>


using namespace tiny_lsm;

// ---- helpers -------------------------------------------------------

static std::string makeValue(size_t sz, char fill = 'x')
{
    return std::string(sz, fill);
}

static std::string tmpDir(const std::string &name)
{
    std::string p = "/tmp/test_wisckey_" + name;
    std::filesystem::remove_all(p);
    std::filesystem::create_directories(p);
    return p;
}

static std::shared_ptr<BlockCache> makeCache()
{
    return std::make_shared<BlockCache>(256, 2);
}

// ---- VLog unit tests -----------------------------------------------

TEST(VLogAppendRead, Single)
{
    std::string path = "/tmp/test_vlog_single.data";
    std::filesystem::remove(path);

    auto vlog = VLog::open(path);
    uint64_t off = vlog->append("hello", "world");
    EXPECT_EQ(off, 0u);
    EXPECT_EQ(vlog->readValue(off, 5), "world");

    std::filesystem::remove(path);
}

TEST(VLogMultiAppend, HundredRecords)
{
    std::string path = "/tmp/test_vlog_multi.data";
    std::filesystem::remove(path);

    auto vlog = VLog::open(path);
    std::vector<uint64_t> offsets;
    std::vector<std::string> values;

    for (int i = 0; i < 100; ++i)
    {
        std::string key = "key" + std::to_string(i);
        std::string val = makeValue(i + 1, 'a' + (i % 26));
        offsets.push_back(vlog->append(key, val));
        values.push_back(val);
    }

    for (int i = 0; i < 100; ++i)
    {
        auto got = vlog->readValue(offsets[i], static_cast<uint32_t>(values[i].size()));
        EXPECT_EQ(got, values[i]) << "mismatch at i=" << i;
    }

    std::filesystem::remove(path);
}

TEST(VLogReopen, PersistAndContinue)
{
    std::string path = "/tmp/test_vlog_reopen.data";
    std::filesystem::remove(path);

    uint64_t off0, off1;
    {
        auto vlog = VLog::open(path);
        off0 = vlog->append("k0", "value0");
        vlog->sync();
    }
    {
        auto vlog = VLog::open(path);
        EXPECT_EQ(vlog->readValue(off0, 6), "value0");
        off1 = vlog->append("k1", "value1");
        EXPECT_GT(off1, off0);
        EXPECT_EQ(vlog->readValue(off1, 6), "value1");
    }

    std::filesystem::remove(path);
}

// ---- SST WiscKey tests -----------------------------------------------

TEST(SSTWiscKeyBuildRead, ThresholdSeparation)
{
    std::string dir = tmpDir("sst_wisckey");
    std::string vlogPath = dir + "/vlog.data";
    std::string sstPath = dir + "/sst_00000.0";

    auto vlog = VLog::open(vlogPath);
    auto cache = makeCache();

    // threshold = 64 bytes: short values inline, long values -> vlog
    SSTBuilder builder(4096, true, vlog, 64);
    builder.add("aaa", "short", 1);             // inline
    builder.add("bbb", makeValue(128, 'B'), 1); // vlog
    builder.add("ccc", makeValue(200, 'C'), 1); // vlog
    builder.add("ddd", "also-short", 1);        // inline

    auto sst = builder.build(0, sstPath, cache);
    EXPECT_TRUE(sst->isWisckey());

    // Verify footer magic: last byte of file must be 0x4B
    FileObj f = FileObj::open(sstPath, false);
    EXPECT_EQ(f.readUint8(f.size() - 1), 0x4Bu);
    EXPECT_EQ(f.readUint8(f.size() - 2), 1u); // storage_mode == 1

    // Read back through iterator
    auto it = sst->begin(1);
    EXPECT_FALSE(it.isEnd());
    EXPECT_EQ((*it).second, "short");
    ++it;
    EXPECT_EQ((*it).second, makeValue(128, 'B'));
    ++it;
    EXPECT_EQ((*it).second, makeValue(200, 'C'));
    ++it;
    EXPECT_EQ((*it).second, "also-short");
    ++it;
    EXPECT_TRUE(it.isEnd());

    std::filesystem::remove_all(dir);
}

TEST(SSTBackwardCompat, OldFormat)
{
    std::string dir = tmpDir("sst_compat");
    std::string sstPath = dir + "/sst_00001.0";
    auto cache = makeCache();

    // Old 2-argument builder (inline only)
    SSTBuilder builder(4096, true);
    builder.add("foo", "bar", 1);
    builder.add("zoo", "baz", 1);
    auto sst = builder.build(1, sstPath, cache);

    EXPECT_FALSE(sst->isWisckey());

    // Reopen without vlog
    auto sst2 = SST::open(1, FileObj::open(sstPath, false), cache);
    EXPECT_FALSE(sst2->isWisckey());

    auto it = sst2->begin(1);
    EXPECT_EQ((*it).second, "bar");

    std::filesystem::remove_all(dir);
}

TEST(SSTTombstoneInline, EmptyValueAlwaysInline)
{
    std::string dir = tmpDir("sst_tombstone");
    std::string vlogPath = dir + "/vlog.data";
    std::string sstPath = dir + "/sst_00002.0";
    auto vlog = VLog::open(vlogPath);
    auto cache = makeCache();

    // threshold = 1: even 1-byte values would go to vlog, but empty stays inline
    SSTBuilder builder(4096, true, vlog, 1);
    builder.add("tomb", "", 1); // tombstone — empty value must stay inline

    auto sst = builder.build(2, sstPath, cache);
    auto it = sst->begin(1);
    EXPECT_FALSE(it.isEnd());
    EXPECT_EQ((*it).second, ""); // tombstone survives as empty

    std::filesystem::remove_all(dir);
}

// ---- LSM integration tests ------------------------------------------

TEST(WiscKeyDisabled, AllInlineFull)
{
    std::string dir = tmpDir("lsm_disabled");
    {
        const_cast<TomlConfig &>(TomlConfig::getInstance())
            .modifyLsmTolMemSizeLimit(64 * 1024 * 1024);

        LSM lsm(dir);

        for (int i = 0; i < 50; ++i)
        {
            lsm.put("key" + std::to_string(i), makeValue(100, 'v'));
        }
        lsm.flush();

        // All values must be readable
        for (int i = 0; i < 50; ++i)
        {
            auto res = lsm.get("key" + std::to_string(i));
            ASSERT_TRUE(res.has_value()) << "missing key" << i;
            EXPECT_EQ(res.value(), makeValue(100, 'v'));
        }
    }
    std::filesystem::remove_all(dir);
}

TEST(WiscKeyPutGet, LargeValueViaVLog)
{
    std::string dir = tmpDir("lsm_putget");
    std::string vlogPath = dir + "/vlog.data";

    {
        auto vlog = VLog::open(vlogPath);
        auto cache = makeCache();

        // Build a WiscKey SST directly
        std::string sstPath = dir + "/sst_wk.0";
        SSTBuilder builder(4096, true, vlog, 64);
        std::string large = makeValue(200, 'Z');
        builder.add("mykey", large, 1);
        auto sst = builder.build(0, sstPath, cache);

        EXPECT_TRUE(sst->isWisckey());
        auto it = sst->get("mykey", 1);
        EXPECT_FALSE(it.isEnd());
        EXPECT_EQ((*it).second, large);
    }
    std::filesystem::remove_all(dir);
}

TEST(WiscKeyPutRemove, TombstoneCorrect)
{
    std::string dir = tmpDir("lsm_remove");
    std::string vlogPath = dir + "/vlog.data";

    {
        auto vlog = VLog::open(vlogPath);
        auto cache = makeCache();

        std::string sstPath = dir + "/sst_wk2.0";
        SSTBuilder builder(4096, true, vlog, 64);
        std::string large = makeValue(200, 'R');
        builder.add("delkey", large, 1);
        builder.add("delkey", "", 2); // tombstone at newer tranc_id
        auto sst = builder.build(0, sstPath, cache);

        // Iterate with keep_all_versions=true to see all entries
        auto it = sst->begin(2, true);
        EXPECT_FALSE(it.isEnd());
        // First entry seen is tranc_id=1 (insertion order), resolved via vlog
        EXPECT_EQ((*it).second, large);
        ++it;
        // Second entry is the tombstone at tranc_id=2
        EXPECT_EQ((*it).second, "");
    }
    std::filesystem::remove_all(dir);
}

TEST(WiscKeyPersistence, FlushAndReopen)
{
    std::string dir = tmpDir("lsm_persist");

    const int kN = 200;
    const size_t kSmall = 10;
    const size_t kLarge = 128;

    // Phase 1: write
    {
        const_cast<TomlConfig &>(TomlConfig::getInstance())
            .modifyLsmTolMemSizeLimit(1); // force flush every put
        LSM lsm(dir);

        for (int i = 0; i < kN; ++i)
        {
            std::string key = "key" + std::to_string(i);
            size_t sz = (i % 2 == 0) ? kSmall : kLarge;
            lsm.put(key, makeValue(sz, 'a' + (i % 26)));
        }
        lsm.flushAll();
    }

    // Phase 2: reopen and verify
    {
        const_cast<TomlConfig &>(TomlConfig::getInstance())
            .modifyLsmTolMemSizeLimit(64 * 1024 * 1024);
        LSM lsm(dir);
        for (int i = 0; i < kN; ++i)
        {
            std::string key = "key" + std::to_string(i);
            size_t sz = (i % 2 == 0) ? kSmall : kLarge;
            auto res = lsm.get(key);
            ASSERT_TRUE(res.has_value()) << "missing " << key;
            EXPECT_EQ(res.value(), makeValue(sz, 'a' + (i % 26))) << key;
        }
    }

    std::filesystem::remove_all(dir);
}

TEST(WiscKeyCompaction, L0L1Compact)
{
    std::string dir = tmpDir("lsm_compact");

    {
        // Small mem limit forces many flushes -> compaction
        const_cast<TomlConfig &>(TomlConfig::getInstance())
            .modifyLsmTolMemSizeLimit(1);
        LSM lsm(dir);

        for (int i = 0; i < 100; ++i)
        {
            std::string key = "ckey" + std::to_string(i);
            lsm.put(key, makeValue(80, 'c'));
        }
        lsm.flushAll();

        // All values still accessible after compaction
        for (int i = 0; i < 100; ++i)
        {
            std::string key = "ckey" + std::to_string(i);
            auto res = lsm.get(key);
            ASSERT_TRUE(res.has_value()) << "missing " << key;
            EXPECT_EQ(res.value(), makeValue(80, 'c'));
        }
    }

    std::filesystem::remove_all(dir);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
