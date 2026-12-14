#include "logger/logger.h"
#include "redis_wrapper/redis_wrapper.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>


using namespace ::tiny_lsm;

class RedisCommandsTest : public ::testing::Test
{

protected:

    void SetUp() override
    {
        // 初始化 LSM 引擎
        m_testDir = "test_lsm_data";
        if (std::filesystem::exists(m_testDir))
        {
            std::filesystem::remove_all(m_testDir);
        }
        std::filesystem::create_directory(m_testDir);
    }

    void TearDown() override
    {
        // Clean up test directory
        if (std::filesystem::exists(m_testDir))
        {
            std::filesystem::remove_all(m_testDir);
        }
    }

    std::string m_testDir;
};

TEST_F(RedisCommandsTest, SetAndGet)
{
    RedisWrapper lsm(m_testDir);

    std::vector<std::string> setArgs = {"SET", "mykey", "myvalue"};
    std::vector<std::string> getArgs = {"GET", "mykey"};

    EXPECT_EQ(lsm.set(setArgs), "+OK\r\n");
    EXPECT_EQ(lsm.get(getArgs), "$7\r\nmyvalue\r\n");
}

TEST_F(RedisCommandsTest, IncrAndDecr)
{
    RedisWrapper lsm(m_testDir);

    std::vector<std::string> incrArgs = {"INCR", "counter"};
    std::vector<std::string> decrArgs = {"DECR", "counter"};

    EXPECT_EQ(lsm.incr(incrArgs), "1");
    EXPECT_EQ(lsm.incr(incrArgs), "2");
    EXPECT_EQ(lsm.decr(decrArgs), "1");
    EXPECT_EQ(lsm.decr(decrArgs), "0");
    EXPECT_EQ(lsm.decr(decrArgs), "-1");
}

TEST_F(RedisCommandsTest, Expire)
{
    RedisWrapper lsm(m_testDir);

    std::vector<std::string> setArgs = {"SET", "mykey", "myvalue"};
    std::vector<std::string> expireArgs = {"EXPIRE", "mykey", "1"};
    std::vector<std::string> getArgs = {"GET", "mykey"};

    EXPECT_EQ(lsm.set(setArgs), "+OK\r\n");

    // GET key
    EXPECT_EQ(lsm.get(getArgs), "$7\r\nmyvalue\r\n");

    // 设置过期时间
    EXPECT_EQ(lsm.expire(expireArgs), ":1\r\n");

    // 马上 GET key
    EXPECT_EQ(lsm.get(getArgs), "$7\r\nmyvalue\r\n");

    // 等待 2 秒，确保键过期
    std::this_thread::sleep_for(std::chrono::seconds(2));
    EXPECT_EQ(lsm.get(getArgs), "$-1\r\n");
}

TEST_F(RedisCommandsTest, HSetAndHGet)
{
    RedisWrapper lsm(m_testDir);

    std::string key = "myhash";
    std::string field1 = "field1";
    std::string value1 = "value1";
    std::string field2 = "field2";
    std::string value2 = "value2";

    // HSET
    std::vector<std::string> hsetArgs1 = {"HSET", key, field1, value1};
    EXPECT_EQ(lsm.hset(hsetArgs1), ":1\r\n");
    std::vector<std::string> hsetArgs2 = {"HSET", key, field2, value2};
    EXPECT_EQ(lsm.hset(hsetArgs2), ":1\r\n");

    // HGET
    std::vector<std::string> hgetArgs1 = {"HGET", key, field1};
    EXPECT_EQ(lsm.hget(hgetArgs1),
              "$" + std::to_string(value1.size()) + "\r\n" + value1 + "\r\n");
    std::vector<std::string> hgetArgs2 = {"HGET", key, field2};
    EXPECT_EQ(lsm.hget(hgetArgs2),
              "$" + std::to_string(value2.size()) + "\r\n" + value2 + "\r\n");
}

TEST_F(RedisCommandsTest, HDel)
{
    RedisWrapper lsm(m_testDir);

    std::string key = "myhash";
    std::string field1 = "field1";
    std::string value1 = "value1";
    std::string field2 = "field2";
    std::string value2 = "value2";

    // HSET
    std::vector<std::string> hsetArgs1 = {"HSET", key, field1, value1};
    EXPECT_EQ(lsm.hset(hsetArgs1), ":1\r\n");
    std::vector<std::string> hsetArgs2 = {"HSET", key, field2, value2};
    EXPECT_EQ(lsm.hset(hsetArgs2), ":1\r\n");

    // HDEL
    std::vector<std::string> hdelArgs = {"HDEL", key, field1};
    EXPECT_EQ(lsm.hdel(hdelArgs), ":1\r\n");
    std::vector<std::string> hgetArgs1 = {"HGET", key, field1};
    EXPECT_EQ(lsm.hget(hgetArgs1), "$-1\r\n"); // Field1 should be deleted
    std::vector<std::string> hgetArgs2 = {"HGET", key, field2};
    EXPECT_EQ(lsm.hget(hgetArgs2), "$" + std::to_string(value2.size()) + "\r\n" +
                                       value2 +
                                       "\r\n"); // Field2 should still exist
}

TEST_F(RedisCommandsTest, HKeys)
{
    RedisWrapper lsm(m_testDir);

    std::string key = "myhash";
    std::string field1 = "field1";
    std::string value1 = "value1";
    std::string field2 = "field2";
    std::string value2 = "value2";

    // HSET
    std::vector<std::string> hsetArgs1 = {"HSET", key, field1, value1};
    EXPECT_EQ(lsm.hset(hsetArgs1), ":1\r\n");
    std::vector<std::string> hsetArgs2 = {"HSET", key, field2, value2};
    EXPECT_EQ(lsm.hset(hsetArgs2), ":1\r\n");

    // HKEYS
    std::string expectedKeys =
        "*2\r\n$" + std::to_string(field1.size()) + "\r\n" + field1 + "\r\n$" +
        std::to_string(field2.size()) + "\r\n" + field2 + "\r\n";
    std::vector<std::string> hkeysArgs = {"HKEYS", key};
    EXPECT_EQ(lsm.hkeys(hkeysArgs), expectedKeys);
}

TEST_F(RedisCommandsTest, HGetWithTTL)
{
    RedisWrapper lsm(m_testDir);

    std::string key = "myhash";
    std::string field = "field1";
    std::string value = "value1";

    // HSET
    std::vector<std::string> hsetArgs = {"HSET", key, field, value};
    EXPECT_EQ(lsm.hset(hsetArgs), ":1\r\n");

    // Set TTL
    std::vector<std::string> args{"EXPIRE", key, "1"};
    EXPECT_EQ(lsm.expire(args), ":1\r\n");

    // Wait for TTL to expire
    std::this_thread::sleep_for(std::chrono::seconds(2) +
                                std::chrono::milliseconds(100)); // 1.1 s

    // HGET after TTL expired
    std::vector<std::string> hgetArgs = {"HGET", key, field};
    // EXPECT_EQ(lsm.hget(hget_args), "$-1\r\n");
}

TEST_F(RedisCommandsTest, HExpire)
{
    RedisWrapper lsm(m_testDir);

    std::string key = "myhash";
    std::string field = "field1";
    std::string value = "value1";
    std::string value2 = "value2";

    // HSET
    std::vector<std::string> hsetArgs = {"HSET", key, field, value};
    EXPECT_EQ(lsm.hset(hsetArgs), ":1\r\n");

    // Set TTL
    std::vector<std::string> args{"EXPIRE", key, "1"};
    EXPECT_EQ(lsm.expire(args), ":1\r\n");

    // Wait for TTL to expire
    std::this_thread::sleep_for(std::chrono::seconds(2));

    // HGET after TTL expired
    std::vector<std::string> hsetArgs2 = {"HSET", key, field, value2};
    auto res = lsm.hset(hsetArgs2);
    EXPECT_EQ(res, ":1\r\n");

    // HGET after setting new value
    std::vector<std::string> hgetArgs = {"HGET", key, field};
    EXPECT_EQ(lsm.hget(hgetArgs), "$6\r\n" + value2 + "\r\n");
}

TEST_F(RedisCommandsTest, ListOperations)
{
    RedisWrapper lsm(m_testDir);

    std::string key = "mylist";
    std::string value1 = "value1";
    std::string value2 = "value2";
    std::string value3 = "value3";

    // LPUSH
    std::vector<std::string> lpushArgs1 = {"LPUSH", key, value1};
    EXPECT_EQ(lsm.lpush(lpushArgs1), ":1\r\n");
    std::vector<std::string> lpushArgs2 = {"LPUSH", key, value2};
    EXPECT_EQ(lsm.lpush(lpushArgs2), ":2\r\n");

    // RPUSH
    std::vector<std::string> rpushArgs1 = {"RPUSH", key, value3};
    EXPECT_EQ(lsm.rpush(rpushArgs1), ":3\r\n");

    // LLEN
    std::vector<std::string> llenArgs = {"LLEN", key};
    EXPECT_EQ(lsm.llen(llenArgs), ":3\r\n");

    // LRANGE
    std::vector<std::string> lrangeArgs1 = {"LRANGE", key, "0", "-1"};
    std::string expectedLrange1 =
        "*3\r\n$6\r\nvalue2\r\n$6\r\nvalue1\r\n$6\r\nvalue3\r\n";
    EXPECT_EQ(lsm.lrange(lrangeArgs1), expectedLrange1);

    // LPOP
    std::vector<std::string> lpopArgs = {"LPOP", key};
    EXPECT_EQ(lsm.lpop(lpopArgs), "$6\r\nvalue2\r\n");

    // RPOP
    std::vector<std::string> rpopArgs = {"RPOP", key};
    EXPECT_EQ(lsm.rpop(rpopArgs), "$6\r\nvalue3\r\n");

    // LLEN after LPOP and RPOP
    EXPECT_EQ(lsm.llen(llenArgs), ":1\r\n");

    // LRANGE after LPOP and RPOP
    std::vector<std::string> lrangeArgs2 = {"LRANGE", key, "0", "-1"};
    std::string expectedLrange2 = "*1\r\n$6\r\nvalue1\r\n";
    EXPECT_EQ(lsm.lrange(lrangeArgs2), expectedLrange2);
}

TEST_F(RedisCommandsTest, ZSetOperations)
{
    RedisWrapper lsm(m_testDir);

    // 1. 使用 ZADD 添加多个成员到有序集合
    std::vector<std::string> zaddArgs1 = {"ZADD", "myzset", "1", "one",
                                          "2", "two", "3", "three"};
    auto res = lsm.zadd(zaddArgs1);
    EXPECT_EQ(res, ":3\r\n");

    // 2. 使用 ZRANGE 查询有序集合中的成员
    std::vector<std::string> zrangeArgs1 = {"ZRANGE", "myzset", "0", "-1"};
    res = lsm.zrange(zrangeArgs1);
    EXPECT_EQ(res, "*3\r\n$3\r\none\r\n$3\r\ntwo\r\n$5\r\nthree\r\n");

    // 3. 使用 ZCARD 获取有序集合的成员数量
    std::vector<std::string> zcardArgs1 = {"ZCARD", "myzset"};
    res = lsm.zcard(zcardArgs1);
    EXPECT_EQ(res, ":3\r\n");

    // 4. 使用 ZSCORE 获取特定成员的分数
    std::vector<std::string> zscoreArgs1 = {"ZSCORE", "myzset", "two"};
    res = lsm.zscore(zscoreArgs1);
    EXPECT_EQ(res, "$1\r\n2\r\n");

    // 5. 使用 ZINCRBY 增加特定成员的分数
    std::vector<std::string> zincrbyArgs1 = {"ZINCRBY", "myzset", "2", "two"};
    res = lsm.zincrby(zincrbyArgs1);
    EXPECT_EQ(res, ":4\r\n"); // TODO 需要与实际的 redis-server 返回响应对比

    // 6. 再次使用 ZRANGE 查询有序集合中的成员，验证分数是否更新
    res = lsm.zrange(zrangeArgs1);
    EXPECT_EQ(res, "*3\r\n$3\r\none\r\n$5\r\nthree\r\n$3\r\ntwo\r\n");

    // 7. 使用 ZREM 删除特定成员
    std::vector<std::string> zremArgs1 = {"ZREM", "myzset", "one"};
    res = lsm.zrem(zremArgs1);
    EXPECT_EQ(res, ":1\r\n");

    // 8. 再次使用 ZCARD 获取有序集合的成员数量，验证成员是否被删除
    res = lsm.zcard(zcardArgs1);
    EXPECT_EQ(res, ":2\r\n");
}

TEST_F(RedisCommandsTest, SetOperations)
{
    RedisWrapper lsm(m_testDir);

    // 测试 sadd 命令
    std::vector<std::string> saddArgs1 = {"SADD", "myset", "member1", "member2",
                                          "member3"};
    EXPECT_EQ(lsm.sadd(saddArgs1), ":3\r\n");

    // 测试 scard 命令
    std::vector<std::string> scardArgs = {"SCARD", "myset"};
    EXPECT_EQ(lsm.scard(scardArgs), ":3\r\n");

    // 测试 sismember 命令
    std::vector<std::string> sismemberArgs1 = {"SISMEMBER", "myset", "member1"};
    EXPECT_EQ(lsm.sismember(sismemberArgs1), ":1\r\n");
    std::vector<std::string> sismemberArgs2 = {"SISMEMBER", "myset", "member4"};
    EXPECT_EQ(lsm.sismember(sismemberArgs2), ":0\r\n");

    // 测试 smembers 命令
    std::vector<std::string> smembersArgs = {"SMEMBERS", "myset"};
    std::string expectedSmembers =
        "*3\r\n$7\r\nmember1\r\n$7\r\nmember2\r\n$7\r\nmember3\r\n";
    EXPECT_EQ(lsm.smembers(smembersArgs), expectedSmembers);

    // 测试 srem 命令
    std::vector<std::string> sremArgs1 = {"SREM", "myset", "member1", "member3"};
    EXPECT_EQ(lsm.srem(sremArgs1), ":2\r\n");

    // 再次测试 scard 命令
    EXPECT_EQ(lsm.scard(scardArgs), ":1\r\n");

    // 再次测试 smembers 命令
    std::string expectedSmembersAfterRem = "*1\r\n$7\r\nmember2\r\n";
    EXPECT_EQ(lsm.smembers(smembersArgs), expectedSmembersAfterRem);

    // 再次测试 sismember 命令
    std::vector<std::string> sismemberArgs3 = {"SISMEMBER", "myset", "member1"};
    EXPECT_EQ(lsm.sismember(sismemberArgs3), ":0\r\n");
    std::vector<std::string> sismemberArgs4 = {"SISMEMBER", "myset", "member2"};
    EXPECT_EQ(lsm.sismember(sismemberArgs4), ":1\r\n");
    std::vector<std::string> sismemberArgs5 = {"SISMEMBER", "myset", "member3"};
    EXPECT_EQ(lsm.sismember(sismemberArgs5), ":0\r\n");
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    initSpdlogFile();
    return RUN_ALL_TESTS();
}
