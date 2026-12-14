#ifndef _TINY_LSM_SERVER_INCLUDE_HANDLER_H_INCLUDED_
#define _TINY_LSM_SERVER_INCLUDE_HANDLER_H_INCLUDED_
#include "redis_wrapper/redis_wrapper.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>


using namespace ::tiny_lsm;

enum class OPS
{
    // 测试操作
    PING,
    // IO操作
    FLUSHALL,
    SAVE,
    // 基础操作
    GET,
    SET,
    DEL,
    INCR,
    DECR,
    EXPIRE,
    TTL,
    // 哈希操作
    HSET,
    HGET,
    HDEL,
    HKEYS,
    // 链表操作
    LPUSH,
    RPUSH,
    LPOP,
    RPOP,
    LLEN,
    LRANGE,
    // 有序集合操作
    ZADD,
    ZREM,
    ZRANGE,
    ZCARD,
    ZSCORE,
    ZINCRBY,
    ZRANK,
    // 集合操作
    SADD,
    SREM,
    SISMEMBER,
    SCARD,
    SMEMBERS,
    // 其他
    UNKNOWN,
};

OPS string2Ops(const std::string &opStr);

std::string flushallHandler(RedisWrapper &engine);
std::string saveHandler(RedisWrapper &engine);

// 基础操作
std::string setHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string getHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string delHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string incrHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string decrHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string expireHandler(std::vector<std::string> &args,
                          RedisWrapper &engine);
std::string ttlHandler(std::vector<std::string> &args, RedisWrapper &engine);

// 哈希操作
std::string hsetHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string hgetHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string hdelHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string hkeysHandler(std::vector<std::string> &args, RedisWrapper &engine);

// 链表操作
std::string lpushHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string rpushHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string lpopHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string rpopHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string llenHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string lrangeHandler(std::vector<std::string> &args,
                          RedisWrapper &engine);

// 集合操作
std::string zaddHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string zremHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string zrangeHandler(std::vector<std::string> &args,
                          RedisWrapper &engine);
std::string zcardHandler(std::vector<std::string> &args, RedisWrapper &engine);
std::string zscoreHandler(std::vector<std::string> &args,
                          RedisWrapper &engine);
std::string zincrbyHandler(std::vector<std::string> &args,
                           RedisWrapper &engine);

std::string zrankHandler(std::vector<std::string> &args, RedisWrapper &engine);

// 无序集合操作
std::string saddHandler(std::vector<std::string> &args, RedisWrapper &engine);

std::string sremHandler(std::vector<std::string> &args, RedisWrapper &engine);

std::string sismemberHandler(std::vector<std::string> &args,
                             RedisWrapper &engine);

std::string scardHandler(std::vector<std::string> &args, RedisWrapper &engine);

std::string smembersHandler(std::vector<std::string> &args,
                            RedisWrapper &engine);


#endif
