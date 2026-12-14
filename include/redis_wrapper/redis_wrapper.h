#ifndef _TINY_LSM_REDIS_WRAPPER_REDIS_WRAPPER_H_INCLUDED_
#define _TINY_LSM_REDIS_WRAPPER_REDIS_WRAPPER_H_INCLUDED_
#include "lsm/engine.h"
#include <memory>

namespace tiny_lsm
{
std::vector<std::string>
getFiledsFromHashValue(const std::optional<std::string> &fieldListOpt);

std::string getHashValueFromFields(const std::vector<std::string> &fields);

inline std::string getHashFiledKey(const std::string &key,
                                   const std::string &field);

inline bool isValueHash(const std::string &key);

inline std::string getExplireKey(const std::string &key);

class RedisWrapper
{

private:

    std::unique_ptr<LSM> m_lsm;

    std::shared_mutex m_redisMtx;

private:

    // 检查 hash 的 key 是否过期并清理, 过期返回 true
    bool expireHashClean(const std::string &key,
                         std::shared_lock<std::shared_mutex> &rlock);

    bool expireListClean(const std::string &key,
                         std::shared_lock<std::shared_mutex> &rlock);

    bool expireZsetClean(const std::string &key,
                         std::shared_lock<std::shared_mutex> &rlock);

    bool expireSetClean(const std::string &key,
                        std::shared_lock<std::shared_mutex> &rlock);

public:

    RedisWrapper(const std::string &dbPath);

    void clear();

    void flushall();

    // ************************* Redis Command Parser *************************
    // 基础操作
    std::string set(std::vector<std::string> &args);

    std::string get(std::vector<std::string> &args);

    std::string incr(std::vector<std::string> &args);

    std::string decr(std::vector<std::string> &args);

    std::string expire(std::vector<std::string> &args);

    std::string del(std::vector<std::string> &args);

    std::string ttl(std::vector<std::string> &args);

    // 哈希操作
    std::string hset(std::vector<std::string> &args);

    std::string hget(std::vector<std::string> &args);

    std::string hdel(std::vector<std::string> &args);

    std::string hkeys(std::vector<std::string> &args);

    // 链表操作
    std::string lpush(std::vector<std::string> &args);

    std::string rpush(std::vector<std::string> &args);

    std::string lpop(std::vector<std::string> &args);

    std::string rpop(std::vector<std::string> &args);

    std::string llen(std::vector<std::string> &args);

    std::string lrange(std::vector<std::string> &args);

    // 有序集合操作
    std::string zadd(std::vector<std::string> &args);

    std::string zrem(std::vector<std::string> &args);

    std::string zrange(std::vector<std::string> &args);

    std::string zcard(std::vector<std::string> &args);

    std::string zscore(std::vector<std::string> &args);

    std::string zincrby(std::vector<std::string> &args);

    std::string zrank(std::vector<std::string> &args);

    // 无序集合操作
    std::string sadd(std::vector<std::string> &args);

    std::string srem(std::vector<std::string> &args);

    std::string sismember(std::vector<std::string> &args);

    std::string scard(std::vector<std::string> &args);

    std::string smembers(std::vector<std::string> &args);

private:

    // ************************* Redis Command Handler *************************
    // 基础操作
    std::string redisIncr(const std::string &key);

    std::string redisDecr(const std::string &key);

    std::string redisExpire(const std::string &key, std::string secondsCount);

    std::string redisSet(std::string &key, std::string &value);

    std::string redisGet(std::string &key);

    std::string redisDel(std::vector<std::string> &args);

    std::string redisTtl(std::string &key);

    // 哈希操作
    std::string redisHset(const std::string &key, const std::string &field,
                          const std::string &value);

    std::string redisHsetBatch(
        const std::string &key,
        std::vector<std::pair<std::string, std::string>> &fieldValuePairs);

    std::string redisHget(const std::string &key, const std::string &field);

    std::string redisHdel(const std::string &key, const std::string &field);

    std::string redisHkeys(const std::string &key);

    // 链表操作
    std::string redisLpush(const std::string &key, const std::string &value);

    std::string redisRpush(const std::string &key, const std::string &value);

    std::string redisLpop(const std::string &key);

    std::string redisRpop(const std::string &key);

    std::string redisLlen(const std::string &key);

    std::string redisLrange(const std::string &key, int start, int stop);

    // 有序集合操作
    std::string redisZadd(std::vector<std::string> &args);

    std::string redisZrem(std::vector<std::string> &args);

    std::string redisZrange(std::vector<std::string> &args);

    std::string redisZcard(const std::string &key);

    std::string redisZscore(const std::string &key, const std::string &elem);

    std::string redisZincrby(const std::string &key,
                             const std::string &increment,
                             const std::string &elem);

    std::string redisZrank(const std::string &key, const std::string &elem);

    // 无序集合操作
    std::string redisSadd(std::vector<std::string> &args);

    std::string redisSrem(std::vector<std::string> &args);

    std::string redisSismember(const std::string &key,
                               const std::string &member);

    std::string redisScard(const std::string &key);

    std::string redisSmembers(const std::string &key);
};
} // namespace tiny_lsm


#endif
