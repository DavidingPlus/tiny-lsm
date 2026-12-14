#include "redis_wrapper/redis_wrapper.h"
#include "config/config.h"
#include "consts.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <optional>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tiny_lsm
{

// Helper functions
RedisWrapper::RedisWrapper(const std::string &dbPath)
{
    this->m_lsm = std::make_unique<LSM>(dbPath);
}

std::vector<std::string>
getFiledsFromHashValue(const std::optional<std::string> &fieldListOpt)
{
    std::string fieldList = fieldListOpt.value_or("");
    if (!fieldList.empty())
    {
        // 去除前缀后才是字段列表
        std::string preffix = TomlConfig::getInstance().getRedisHashValuePreffix();
        fieldList =
            fieldList.substr(preffix.size(), fieldList.size() - preffix.size());
    }
    std::vector<std::string> fields;
    std::istringstream iss(fieldList);
    std::string token;
    while (std::getline(iss, token,
                        TomlConfig::getInstance().getRedisFieldSeparator()))
    {
        fields.push_back(token);
    }
    return fields;
}

std::string getHashValueFromFields(const std::vector<std::string> &fields)
{
    std::ostringstream oss;
    oss << TomlConfig::getInstance().getRedisHashValuePreffix();
    for (size_t i = 0; i < fields.size(); ++i)
    {
        if (i > 0)
            oss << TomlConfig::getInstance().getRedisFieldSeparator();
        oss << fields[i];
    }
    return oss.str();
}

inline std::string getHashFiledKey(const std::string &key,
                                   const std::string &field)
{
    return TomlConfig::getInstance().getRedisFieldPrefix() + key + "_" + field;
}

inline bool isValueHash(const std::string &key)
{
    return key.find(TomlConfig::getInstance().getRedisHashValuePreffix()) == 0;
}

inline std::string getExplireKey(const std::string &key)
{
    return TomlConfig::getInstance().getRedisExpireHeader() + key;
}

std::string getZsetKeySocre(const std::string &key,
                            const std::string &score)
{
    std::ostringstream oss;
    oss << std::setw(TomlConfig::getInstance().getRedisSortedSetScoreLen())
        << std::setfill('0') << score;

    std::string formattedScore = oss.str();

    std::string res = TomlConfig::getInstance().getRedisSortedSetPrefix() + key +
                      "_SCORE_" + formattedScore;
    return res;
}

inline std::string getZsetKeyElem(const std::string &key,
                                  const std::string &elem)
{
    return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_ELEM_" +
           elem;
}

inline std::string getZsetKeyPreffix(const std::string &key)
{
    return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_";
}

inline std::string getZsetScorePreffix(const std::string &key)
{
    return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_SCORE_";
}

inline std::string getZsetElemPreffix(const std::string &key)
{
    return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_ELEM_";
}

inline std::string getZsetScoreItem(const std::string &key)
{
    // 定义 _SCORE_ 的前缀
    const std::string kScorePrefix = "_SCORE_";

    // 找到 _SCORE_ 的位置
    size_t scorePos = key.find(kScorePrefix);

    // 如果找到了 _SCORE_，则返回其右边的部分；否则返回空字符串
    if (scorePos != std::string::npos)
    {
        return key.substr(scorePos + kScorePrefix.size());
    }
    else
    {
        return "";
    }
}

inline std::string getSetKeyPreffix(const std::string &key)
{
    return TomlConfig::getInstance().getRedisSetPrefix() + key + "_";
}

inline std::string getSetMemberKey(const std::string &key,
                                   const std::string &elem)
{
    return TomlConfig::getInstance().getRedisSetPrefix() + key + "_" + elem;
}

inline std::string getSetMemberValue()
{
    return "1";
}

inline std::string getSetMemberPrefix(const std::string &key)
{
    return TomlConfig::getInstance().getRedisSetPrefix() + key + "_";
}

bool isExpired(const std::optional<std::string> &expireStr,
               std::time_t *nowTime)
{
    if (!expireStr.has_value())
    {
        return false;
    }
    auto now = std::chrono::system_clock::now();
    auto nowTimeT = std::chrono::system_clock::to_time_t(now);

    if (nowTime != nullptr)
    {
        *nowTime = nowTimeT;
    }

    // 检查是否过期
    return (std::stoll(expireStr.value()) < nowTimeT);
}

std::string getExpireTime(const std::string &secondsCount)
{
    // 获取当前时间戳, 以秒为单位
    auto now = std::chrono::system_clock::now();
    auto nowTimeT = std::chrono::system_clock::to_time_t(now);

    auto timeAdd = std::stoll(secondsCount);

    // 将时间戳转换为字符串
    std::string expireTimeStr = std::to_string(nowTimeT + timeAdd);
    return expireTimeStr;
}

std::vector<std::string> split(const std::string &str, char delimiter)
{
    std::vector<std::string> tokens;
    std::istringstream iss(str);
    std::string token;
    while (std::getline(iss, token, delimiter))
    {
        tokens.push_back(token);
    }
    return tokens;
}

std::string join(const std::vector<std::string> &elements, char delimiter)
{
    std::ostringstream oss;
    for (size_t i = 0; i < elements.size(); ++i)
    {
        if (i > 0)
        {
            oss << delimiter;
        }
        oss << elements[i];
    }
    return oss.str();
}

// ************************ Redis *************************
bool RedisWrapper::expireHashClean(
    const std::string &key, std::shared_lock<std::shared_mutex> &rlock)
{
    std::string expireKey = getExplireKey(key);
    auto expireQuery = this->m_lsm->get(expireKey);

    if (isExpired(expireQuery, nullptr))
    {
        // 整个哈希数据结构都过期了, 需要删除所有的字段
        // 先升级锁
        rlock.unlock();                                        // 解锁读锁
        std::unique_lock<std::shared_mutex> wlock(m_redisMtx); // 写锁
        auto fileds = getFiledsFromHashValue(m_lsm->get(key));
        for (const auto &field : fileds)
        {
            std::string fieldKey = getHashFiledKey(key, field);
            m_lsm->remove(fieldKey);
        }
        m_lsm->remove(key);
        m_lsm->remove(expireKey);
        return true;
    }
    return false;
}

bool RedisWrapper::expireListClean(
    const std::string &key, std::shared_lock<std::shared_mutex> &rlock)
{
    std::string expireKey = getExplireKey(key);
    auto expireQuery = this->m_lsm->get(expireKey);
    if (isExpired(expireQuery, nullptr))
    {
        // 链表都过期了, 需要删除链表
        // 先升级锁
        rlock.unlock();                                        // 解锁读锁
        std::unique_lock<std::shared_mutex> wlock(m_redisMtx); // 写锁
        m_lsm->remove(key);
        m_lsm->remove(expireKey);
        return true;
    }
    return false;
}

bool RedisWrapper::expireZsetClean(
    const std::string &key, std::shared_lock<std::shared_mutex> &rlock)
{
    std::string expireKey = getExplireKey(key);
    auto expireQuery = this->m_lsm->get(expireKey);
    if (isExpired(expireQuery, nullptr))
    {
        // 都过期了, 需要删除zset
        // 先升级锁
        rlock.unlock();                                        // 解锁读锁
        std::unique_lock<std::shared_mutex> wlock(m_redisMtx); // 写锁
        m_lsm->remove(key);
        m_lsm->remove(expireKey);
        auto preffix = getZsetKeyPreffix(key);
        auto resultElem = this->m_lsm->lsmItersMonotonyPredicate(
            0, [&preffix](const std::string &elem)
            {
                return -elem.compare(0, preffix.size(), preffix);
            });
        if (resultElem.has_value())
        {
            auto [elemBegin, elemEnd] = resultElem.value();
            std::vector<std::string> removeVec;
            for (; elemBegin != elemEnd; ++elemBegin)
            {
                removeVec.push_back(elemBegin->first);
            }
            m_lsm->removeBatch(removeVec);
        }
        return true;
    }
    return false;
}

bool RedisWrapper::expireSetClean(
    const std::string &key, std::shared_lock<std::shared_mutex> &rlock)
{
    std::string expireKey = getExplireKey(key);
    auto expireQuery = this->m_lsm->get(expireKey);
    if (isExpired(expireQuery, nullptr))
    {
        // set都过期了, 需要删除set
        // 先升级锁
        rlock.unlock();                                        // 解锁读锁
        std::unique_lock<std::shared_mutex> wlock(m_redisMtx); // 写锁
        m_lsm->remove(key);
        m_lsm->remove(expireKey);
        auto preffix = getSetKeyPreffix(key);
        auto resultElem = this->m_lsm->lsmItersMonotonyPredicate(
            0, [&preffix](const std::string &elem)
            {
                return -elem.compare(0, preffix.size(), preffix);
            });
        if (resultElem.has_value())
        {
            auto [elemBegin, elemEnd] = resultElem.value();
            std::vector<std::string> removeVec;
            for (; elemBegin != elemEnd; ++elemBegin)
            {
                removeVec.push_back(elemBegin->first);
            }
            m_lsm->removeBatch(removeVec);
        }
        return true;
    }
    return false;
}

// ************************* Redis Command *************************
// 基础操作
std::string RedisWrapper::set(std::vector<std::string> &args)
{
    return redisSet(args[1], args[2]);
}

std::string RedisWrapper::get(std::vector<std::string> &args)
{
    return redisGet(args[1]);
}

std::string RedisWrapper::del(std::vector<std::string> &args)
{
    return redisDel(args);
}

std::string RedisWrapper::incr(std::vector<std::string> &args)
{
    return redisIncr(args[1]);
}

std::string RedisWrapper::decr(std::vector<std::string> &args)
{
    return redisDecr(args[1]);
}

std::string RedisWrapper::expire(std::vector<std::string> &args)
{
    return redisExpire(args[1], args[2]);
}

std::string RedisWrapper::ttl(std::vector<std::string> &args)
{
    return redisTtl(args[1]);
}

// 哈希操作
std::string RedisWrapper::hset(std::vector<std::string> &args)
{
    // return redis_hset(args[1], args[2], args[3]);
    if (args.size() < 4 || (args.size() - 1) % 2 != 1)
    {
        return "-ERR wrong number of arguments for 'hset' command\r\n";
    }

    const std::string &key = args[1];
    std::vector<std::pair<std::string, std::string>> fieldValues;

    // 从第2个参数开始，每两个为一组 field-value
    for (size_t i = 2; i < args.size(); i += 2)
    {
        if (i + 1 >= args.size())
            break; // 防止越界
        fieldValues.emplace_back(args[i], args[i + 1]);
    }
    return redisHsetBatch(key, fieldValues);
}

std::string RedisWrapper::hget(std::vector<std::string> &args)
{
    return redisHget(args[1], args[2]);
}

std::string RedisWrapper::hdel(std::vector<std::string> &args)
{
    return redisHdel(args[1], args[2]);
}

std::string RedisWrapper::hkeys(std::vector<std::string> &args)
{
    return redisHkeys(args[1]);
}

// 链表操作
std::string RedisWrapper::lpush(std::vector<std::string> &args)
{
    return redisLpush(args[1], args[2]);
}

std::string RedisWrapper::rpush(std::vector<std::string> &args)
{
    return redisRpush(args[1], args[2]);
}

std::string RedisWrapper::lpop(std::vector<std::string> &args)
{
    return redisLpop(args[1]);
}

std::string RedisWrapper::rpop(std::vector<std::string> &args)
{
    return redisRpop(args[1]);
}

std::string RedisWrapper::llen(std::vector<std::string> &args)
{
    return redisLlen(args[1]);
}

std::string RedisWrapper::lrange(std::vector<std::string> &args)
{
    int start = std::stoi(args[2]);
    int end = std::stoi(args[3]);

    return redisLrange(args[1], start, end);
}

// 有序集合操作
std::string RedisWrapper::zadd(std::vector<std::string> &args)
{
    return redisZadd(args);
}

std::string RedisWrapper::zrem(std::vector<std::string> &args)
{
    return redisZrem(args);
}

std::string RedisWrapper::zrange(std::vector<std::string> &args)
{
    return redisZrange(args);
}

std::string RedisWrapper::zcard(std::vector<std::string> &args)
{

    return redisZcard(args[1]);
}

std::string RedisWrapper::zscore(std::vector<std::string> &args)
{
    return redisZscore(args[1], args[2]);
}

std::string RedisWrapper::zincrby(std::vector<std::string> &args)
{
    return redisZincrby(args[1], args[2], args[3]);
}

std::string RedisWrapper::zrank(std::vector<std::string> &args)
{
    return redisZrank(args[1], args[2]);
}

// 无序集合操作
std::string RedisWrapper::sadd(std::vector<std::string> &args)
{
    return redisSadd(args);
}

std::string RedisWrapper::srem(std::vector<std::string> &args)
{
    return redisSrem(args);
}

std::string RedisWrapper::sismember(std::vector<std::string> &args)
{
    return redisSismember(args[1], args[2]);
}

std::string RedisWrapper::scard(std::vector<std::string> &args)
{
    return redisScard(args[1]);
}

std::string RedisWrapper::smembers(std::vector<std::string> &args)
{
    return redisSmembers(args[1]);
}

void RedisWrapper::clear()
{
    this->m_lsm->clear();
}

void RedisWrapper::flushall()
{
    this->m_lsm->flush();
}

// *********************** Redis ***********************
// 基础操作
std::string RedisWrapper::redisIncr(const std::string &key)
{
    // 该操作需要原子性
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁
    auto originalVale = this->m_lsm->get(key);
    if (!originalVale.has_value())
    {
        this->m_lsm->put(key, "1");
        return "1";
    }
    auto newValue = std::to_string(std::stoll(originalVale.value()) + 1);
    this->m_lsm->put(key, newValue);
    return newValue;
}

std::string RedisWrapper::redisDel(std::vector<std::string> &args)
{
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁
    int delCount = 0;
    for (int idx = 1; idx < args.size(); idx++)
    {
        std::string curKey = args[idx];
        auto curValue = this->m_lsm->get(curKey);

        if (curValue.has_value())
        {
            // 需要判断这个key的value是不是哈希类型
            if (isValueHash(curValue.value()))
            {
                // 如果是哈希类型, 需要删除所有字段
                auto fieldList = getFiledsFromHashValue(curValue);
                for (const auto &field : fieldList)
                {
                    std::string fieldKey = getHashFiledKey(curKey, field);
                    this->m_lsm->remove(fieldKey);
                }
            }
            this->m_lsm->remove(curKey);
            delCount++;
        }
        std::string expireKey = getExplireKey(curKey);
        if (this->m_lsm->get(expireKey).has_value())
        {
            this->m_lsm->remove(expireKey);
        }
    }
    return ":" + std::to_string(delCount) + "\r\n";
}

std::string RedisWrapper::redisDecr(const std::string &key)
{
    // 该操作需要原子性
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁
    auto originalVale = this->m_lsm->get(key);
    if (!originalVale.has_value())
    {
        this->m_lsm->put(key, "-1");
        return "-1";
    }
    auto newValue = std::to_string(std::stoll(originalVale.value()) - 1);
    this->m_lsm->put(key, newValue);
    return newValue;
}

std::string RedisWrapper::redisExpire(const std::string &key,
                                      std::string secondsCount)
{
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁
    std::string expireKey = getExplireKey(key);

    auto expireTimeStr = getExpireTime(secondsCount);

    // 存储过期时间
    this->m_lsm->put(expireKey, expireTimeStr);

    return ":1\r\n";
}

std::string RedisWrapper::redisSet(std::string &key, std::string &value)
{
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁
    this->m_lsm->put(key, value);
    // 同时如果设置有过期时间, 需要删除过期时间
    std::string expireKey = getExplireKey(key);
    if (this->m_lsm->get(expireKey).has_value())
    {
        this->m_lsm->remove(expireKey);
    }
    return "+OK\r\n";
}

std::string RedisWrapper::redisGet(std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁

    auto keyQuery = this->m_lsm->get(key);

    std::string expireKey = getExplireKey(key);
    auto expireQuery = this->m_lsm->get(expireKey);

    if (keyQuery.has_value())
    {
        // 还需要检测 TTL
        if (expireQuery.has_value())
        {

            // 检查是否过期
            if (isExpired(expireQuery, nullptr))
            {
                // 过期了, 先进行锁升级, 再清理数据
                rlock.unlock();                                        // 解锁读锁
                std::unique_lock<std::shared_mutex> wlock(m_redisMtx); // 写锁
                this->m_lsm->remove(key);
                this->m_lsm->remove(expireKey);
                return "$-1\r\n";
            }
            else
            {
                // 没有过期
                return "$" + std::to_string(keyQuery.value().size()) + "\r\n" +
                       keyQuery.value() + "\r\n";
            }
        }
        else
        {
            // 没有设置过期时间, 直接返回
            return "$" + std::to_string(keyQuery.value().size()) + "\r\n" +
                   keyQuery.value() + "\r\n";
        }
    }
    else
    {
        // key 不存在, 有必要的话清理 expire_key
        if (expireQuery.has_value())
        {
            // 先进行锁升级, 再清理数据
            rlock.unlock();                                        // 解锁读锁
            std::unique_lock<std::shared_mutex> wlock(m_redisMtx); // 写锁
            this->m_lsm->remove(expireKey);
        }
    }
    return "$-1\r\n"; // 表示键不存在
}

std::string RedisWrapper::redisTtl(std::string &key)
{
    std::shared_lock<std::shared_mutex> lock(m_redisMtx); // 读锁

    auto keyQuery = this->m_lsm->get(key);

    std::string expireKey = getExplireKey(key);
    auto expireQuery = this->m_lsm->get(expireKey);

    if (keyQuery.has_value())
    {
        // key 存在, 判断是否过期
        if (expireQuery.has_value())
        {
            std::time_t nowTimeT;
            // 检查是否过期
            if (isExpired(expireQuery, &nowTimeT))
            {
                // 过期了, key不存在
                // 过期了也不删除, ttl这里设计为只读, 删除在之后进行
                // -2 表示 key 不存在
                return ":-2\r\n";
            }
            else
            {
                // 没有过期
                auto now = std::chrono::system_clock::now();
                return ":" +
                       std::to_string(std::stoll(expireQuery.value()) - nowTimeT) +
                       "\r\n";
            }
        }
        else
        {
            // 没有设置过期时间, 返回 -1
            return ":-1\r\n";
        }
    }
    else
    {
        // key 不存在
        return ":-1\r\n";
    }
}

// 哈希操作
std::string RedisWrapper::redisHsetBatch(
    const std::string &key,
    std::vector<std::pair<std::string, std::string>> &fieldValuePairs)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx);
    bool isExpired = expireHashClean(key, rlock);

    if (!isExpired)
    {
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(m_redisMtx);

    // 获取现有字段列表
    auto fieldListOpt = m_lsm->get(key);
    std::vector<std::string> fieldList =
        getFiledsFromHashValue(fieldListOpt);

    int addedCount = 0;
    std::unordered_set<std::string> existingFields(fieldList.begin(),
                                                   fieldList.end());

    // 批量处理字段
    for (const auto &[field, value] : fieldValuePairs)
    {
        std::string fieldKey = getHashFiledKey(key, field);
        m_lsm->put(fieldKey, value);

        if (!existingFields.count(field))
        {
            fieldList.push_back(field);
            existingFields.insert(field);
            addedCount++;
        }
    }

    // 更新字段列表
    m_lsm->put(key, getHashValueFromFields(fieldList));
    return ":" + std::to_string(addedCount) + "\r\n";
}

std::string RedisWrapper::redisHset(const std::string &key,
                                    const std::string &field,
                                    const std::string &value)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁线判断是否过期
    bool isExpired = expireHashClean(key, rlock);

    // 关闭读锁打开写锁
    if (!isExpired)
    {
        // 如果没有过期的话, expire_hash_clean 不会升级读锁, 这里需要手动解锁
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    // 更新字段值
    std::string fieldKey = getHashFiledKey(key, field);
    m_lsm->put(fieldKey, value);

    // 更新字段列表
    auto fieldListOpt = m_lsm->get(key);
    std::vector<std::string> fieldList =
        getFiledsFromHashValue(fieldListOpt);

    if (std::find(fieldList.begin(), fieldList.end(), field) ==
        fieldList.end())
    {
        // 不存在则添加
        fieldList.push_back(field);
        auto newValue = getHashValueFromFields(fieldList);
        m_lsm->put(key, newValue);
    }

    return "+OK\r\n";
}

std::string RedisWrapper::redisHget(const std::string &key,
                                    const std::string &field)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireHashClean(key, rlock);

    if (isExpired)
    {
        return "$-1\r\n";
    }

    std::string fieldKey = getHashFiledKey(key, field);
    auto valueOpt = m_lsm->get(fieldKey);

    if (valueOpt.has_value())
    {
        return "$" + std::to_string(valueOpt->size()) + "\r\n" +
               valueOpt.value() + "\r\n";
    }
    else
    {
        return "$-1\r\n"; // 表示字段不存在
    }
}

std::string RedisWrapper::redisHdel(const std::string &key,
                                    const std::string &field)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁线判断是否过期
    bool isExpired = expireHashClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    // 没有过期的话, expire_hash_clean 不会升级读锁, 这里需要手动解锁
    rlock.unlock();
    std::unique_lock<std::shared_mutex> lock(
        m_redisMtx); // 写锁, 如果过期的话, 读锁在 expire_hash_clean 中已经被释放了

    int delCount = 0;
    // 删除字段值
    std::string fieldKey = getHashFiledKey(key, field);
    if (this->m_lsm->get(fieldKey).has_value())
    {
        delCount++;
        this->m_lsm->remove(fieldKey);
    }

    // 更新字段列表
    auto fieldListOpt = m_lsm->get(key);
    auto fieldList = getFiledsFromHashValue(fieldListOpt);
    auto findRes = std::find(fieldList.begin(), fieldList.end(), field);
    if (findRes != fieldList.end())
    {
        // 存在则删除
        fieldList.erase(findRes);
        if (fieldList.empty())
        {
            // 如果字段列表为空, 则删除 key
            m_lsm->remove(key);
        }
        else
        {
            // 否则更新字段列表
            auto newValue = getHashValueFromFields(fieldList);
            m_lsm->put(key, newValue);
        }
    }

    return ":" + std::to_string(delCount) + "\r\n";
}

std::string RedisWrapper::redisHkeys(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireHashClean(key, rlock);

    if (isExpired)
    {
        return "*0\r\n";
    }

    auto fieldListOpt = m_lsm->get(key);
    std::vector<std::string> fields;
    auto resVec = getFiledsFromHashValue(fieldListOpt);

    std::string resStr = "*";
    resStr += std::to_string(resVec.size()) + "\r\n";
    for (const auto &field : resVec)
    {
        resStr += "$" + std::to_string(field.size()) + "\r\n" + field + "\r\n";
    }

    return resStr;
}

// 链表操作
std::string RedisWrapper::redisLpush(const std::string &key,
                                     const std::string &value)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpire = expireListClean(key, rlock);

    if (!isExpire)
    {
        // 如果过期了, 会执行清理操作, expire_list_clean 会升级读锁
        // 没有过期的话, 读锁仍然存在, 需要手动释放
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    auto listOpt = m_lsm->get(key);
    std::string listValue = listOpt.value_or("");
    if (!listValue.empty())
    {
        listValue =
            value + TomlConfig::getInstance().getRedisListSeparator() + listValue;
    }
    else
    {
        listValue = value;
    }

    m_lsm->put(key, listValue);
    return ":" +
           std::to_string(split(listValue,
                                TomlConfig::getInstance().getRedisListSeparator())
                              .size()) +
           "\r\n";
}

std::string RedisWrapper::redisRpush(const std::string &key,
                                     const std::string &value)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpire = expireListClean(key, rlock);

    if (!isExpire)
    {
        // 如果过期了, 会执行清理操作, expire_list_clean 会升级读锁
        // 没有过期的话, 读锁仍然存在, 需要手动释放
        rlock.unlock();
    }

    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    auto listOpt = m_lsm->get(key);
    std::string listValue = listOpt.value_or("");
    if (!listValue.empty())
    {
        listValue =
            listValue + TomlConfig::getInstance().getRedisListSeparator() + value;
    }
    else
    {
        listValue = value;
    }

    m_lsm->put(key, listValue);
    return ":" +
           std::to_string(split(listValue,
                                TomlConfig::getInstance().getRedisListSeparator())
                              .size()) +
           "\r\n";
}

std::string RedisWrapper::redisLpop(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpire = expireListClean(key, rlock);

    if (isExpire)
    {
        return "$-1\r\n";
    }

    // 没过期的情况, 需要手动释放读锁
    rlock.unlock();                                       // 升级锁
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    auto listOpt = m_lsm->get(key);
    if (!listOpt.has_value())
    {
        return "$-1\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements = split(
        listOpt.value(), TomlConfig::getInstance().getRedisListSeparator());
    if (elements.empty())
    {
        return "$-1\r\n"; // 表示链表为空
    }

    std::string value = elements.front();
    elements.erase(elements.begin());

    if (elements.empty())
    {
        m_lsm->remove(key);
    }
    else
    {
        m_lsm->put(key,
                   join(elements, TomlConfig::getInstance().getRedisListSeparator()));
    }
    return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}

std::string RedisWrapper::redisRpop(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpire = expireListClean(key, rlock);

    if (isExpire)
    {
        return "$-1\r\n";
    }

    // 没过期的情况, 需要手动释放读锁
    rlock.unlock();                                       // 升级锁
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    auto listOpt = m_lsm->get(key);
    if (!listOpt.has_value())
    {
        return "$-1\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements = split(
        listOpt.value(), TomlConfig::getInstance().getRedisListSeparator());
    if (elements.empty())
    {
        return "$-1\r\n"; // 表示链表为空
    }

    std::string value = elements.back();
    elements.pop_back();

    if (elements.empty())
    {
        m_lsm->remove(key);
    }
    else
    {
        m_lsm->put(key,
                   join(elements, TomlConfig::getInstance().getRedisListSeparator()));
    }
    return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}

std::string RedisWrapper::redisLlen(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireListClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    auto listOpt = m_lsm->get(key);
    if (!listOpt.has_value())
    {
        return ":0\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements = split(
        listOpt.value(), TomlConfig::getInstance().getRedisListSeparator());
    return ":" + std::to_string(elements.size()) + "\r\n";
}

std::string RedisWrapper::redisLrange(const std::string &key, int start,
                                      int stop)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpire = expireListClean(key, rlock);

    if (isExpire)
    {
        return "*0\r\n";
    }

    auto listOpt = m_lsm->get(key);
    if (!listOpt.has_value())
    {
        return "*0\r\n"; // 表示链表不存在
    }

    std::vector<std::string> elements = split(
        listOpt.value(), TomlConfig::getInstance().getRedisListSeparator());
    if (elements.empty())
    {
        return "*0\r\n"; // 表示链表为空
    }

    if (start < 0)
        start += elements.size();
    if (stop < 0)
        stop += elements.size();
    if (start < 0)
        start = 0;
    if (stop >= elements.size())
        stop = elements.size() - 1;
    if (start > stop)
        return "*0\r\n";

    std::ostringstream oss;
    oss << "*" << (stop - start + 1) << "\r\n";
    for (int i = start; i <= stop; ++i)
    {
        oss << "$" << elements[i].size() << "\r\n"
            << elements[i] << "\r\n";
    }
    return oss.str();
}

std::string RedisWrapper::redisZadd(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (!isExpired)
    {
        // 如果过期了, 会执行清理操作, expire_hash_clean 会升级读锁
        // 这次操作还会继续, 因为相当于新建
        // 没有过期过期, 需要手动释放读锁
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    std::vector<std::pair<std::string, std::string>> putKvs;
    std::vector<std::string> delKeys;

    auto value = getZsetKeyPreffix(key); // 直接将 前缀 作为 value
    if (!m_lsm->get(value).has_value())
    {
        // 如果不存在, 需要新建
        putKvs.emplace_back(key, value);
    }

    std::vector<std::string> removeKeys;
    int addedCount = 0;
    for (size_t i = 2; i < args.size(); i += 2)
    {
        std::string score = args[i];
        std::string elem = args[i + 1];
        std::string keyScore = getZsetKeySocre(key, score);
        std::string keyElem = getZsetKeyElem(key, elem);

        auto queryElem = m_lsm->get(keyElem);

        if (queryElem.has_value())
        {
            // 将以前的旧记录删除
            std::string originalScore = queryElem.value();
            if (originalScore == score)
            {
                // 不需要更新score
                continue;
            }
            // 需要移除旧 score
            std::string originalKeyScore = getZsetKeySocre(key, originalScore);
            removeKeys.push_back(originalKeyScore);
        }
        putKvs.emplace_back(keyScore, elem);
        putKvs.emplace_back(keyElem, score);
        addedCount++;
    }
    m_lsm->removeBatch(delKeys);
    m_lsm->putBatch(putKvs);

    return ":" + std::to_string(addedCount) + "\r\n";
}

std::string RedisWrapper::redisZrem(std::vector<std::string> &args)
{
    if (args.size() < 3)
    {
        return "-ERR wrong number of arguments for 'zrem' command\r\n";
    }

    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    rlock.unlock();
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    int removedCount = 0;
    for (size_t i = 2; i < args.size(); ++i)
    {
        std::string elem = args[i];
        std::string keyElem = getZsetKeyElem(key, elem);

        auto queryElem = m_lsm->get(keyElem);
        if (queryElem.has_value())
        {
            std::string score = queryElem.value();
            std::string keyScore = getZsetKeySocre(key, score);
            m_lsm->remove(keyElem);
            m_lsm->remove(keyScore);
            removedCount++;
        }
    }

    return ":" + std::to_string(removedCount) + "\r\n";
}

std::string RedisWrapper::redisZrange(std::vector<std::string> &args)
{
    std::string key = args[1];
    int start = std::stoi(args[2]);
    int stop = std::stoi(args[3]);

    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (isExpired)
    {
        return "*0\r\n";
    }

    // 范围查询: 按照 score 查询就能满足 zrange 的顺序
    std::string preffixScore = getZsetScorePreffix(key);
    auto resultElem = this->m_lsm->lsmItersMonotonyPredicate(
        0, [&preffixScore](const std::string &elem)
        {
            return -elem.compare(0, preffixScore.size(), preffixScore);
        });

    if (!resultElem.has_value())
    {
        return "*0\r\n";
    }

    auto [elemBegin, elemEnd] = resultElem.value();
    std::vector<std::pair<std::string, std::string>> elements;
    for (; elemBegin != elemEnd; ++elemBegin)
    {
        std::string keyScore = elemBegin->first;
        std::string elem = elemBegin->second;
        std::string score = getZsetScoreItem(keyScore);
        elements.emplace_back(score, elem);
    }

    if (start < 0)
        start += elements.size();
    if (stop < 0)
        stop += elements.size();
    if (start < 0)
        start = 0;
    if (stop >= elements.size())
        stop = elements.size() - 1;
    if (start > stop)
        return "*0\r\n";

    std::ostringstream oss;
    oss << "*" << (stop - start + 1) << "\r\n";
    for (int i = start; i <= stop; ++i)
    {
        oss << "$" << elements[i].second.size() << "\r\n"
            << elements[i].second << "\r\n";
    }
    return oss.str();
}

std::string RedisWrapper::redisZcard(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    // key_score 和 key_elem 是一对, 所以只需要一个即可
    std::string preffix = getZsetScorePreffix(key);
    auto resultElem = this->m_lsm->lsmItersMonotonyPredicate(
        0, [&preffix](const std::string &elem)
        {
            return -elem.compare(0, preffix.size(), preffix);
        });

    if (!resultElem.has_value())
    {
        return ":0\r\n";
    }

    auto [elemBegin, elemEnd] = resultElem.value();
    int count = 0;
    while (elemBegin != elemEnd)
    {
        count++;
        ++elemBegin;
    }

    return ":" + std::to_string(count) + "\r\n";
}

std::string RedisWrapper::redisZscore(const std::string &key,
                                      const std::string &elem)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (isExpired)
    {
        return "$-1\r\n";
    }

    std::string keyElem = getZsetKeyElem(key, elem);
    auto queryElem = m_lsm->get(keyElem);

    if (queryElem.has_value())
    {
        return "$" + std::to_string(queryElem.value().size()) + "\r\n" +
               queryElem.value() + "\r\n";
    }
    else
    {
        return "$-1\r\n"; // 表示成员不存在
    }
}

std::string RedisWrapper::redisZincrby(const std::string &key,
                                       const std::string &increment,
                                       const std::string &elem)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (!isExpired)
    {
        rlock.unlock();
    }
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    std::string keyElem = getZsetKeyElem(key, elem);
    auto queryElem = m_lsm->get(keyElem);

    uint64_t newScore;
    if (queryElem.has_value())
    {
        std::string originalScore = queryElem.value();
        newScore = std::stol(originalScore) + std::stod(increment);
        std::string originalKeyScore = getZsetKeySocre(key, originalScore);
        m_lsm->remove(originalKeyScore);
    }
    else
    {
        // 如果查询不到, 则相当于新建
        newScore = std::stod(increment);
    }

    std::string newScoreStr = std::to_string(newScore);
    std::string keyScore = getZsetKeySocre(key, newScoreStr);

    m_lsm->put(keyElem, newScoreStr);
    m_lsm->put(keyScore, elem);

    return ":" + newScoreStr + "\r\n";
}

std::string RedisWrapper::redisZrank(const std::string &key,
                                     const std::string &elem)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireZsetClean(key, rlock);

    if (isExpired)
    {
        return "$-1\r\n";
    }

    // 获取元素对应的 score
    std::string keyElem = getZsetKeyElem(key, elem);
    auto queryElem = m_lsm->get(keyElem);

    if (!queryElem.has_value())
    {
        return "$-1\r\n"; // 表示成员不存在
    }

    std::string score = queryElem.value();
    std::string keyScore = getZsetKeySocre(key, score);

    // 获取有序集合的前缀
    std::string preffixScore = getZsetKeyPreffix(key);
    auto resultElem = this->m_lsm->lsmItersMonotonyPredicate(
        0, [&preffixScore](const std::string &elem)
        {
            return -elem.compare(0, preffixScore.size(), preffixScore);
        });

    if (!resultElem.has_value())
    {
        return "$-1\r\n";
    }

    auto [elemBegin, elemEnd] = resultElem.value();
    int rank = 0;
    for (; elemBegin != elemEnd; ++elemBegin)
    {
        if (elemBegin->first == keyScore)
        {
            return ":" + std::to_string(rank) + "\r\n";
        }
        rank++;
    }

    return "$-1\r\n"; // 表示成员不存在
}

std::string RedisWrapper::redisSadd(std::vector<std::string> &args)
{

    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireSetClean(key, rlock);

    if (!isExpired)
    {
        rlock.unlock();
    }

    std::vector<std::pair<std::string, std::string>> putKvs;

    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    for (size_t i = 2; i < args.size(); ++i)
    {
        std::string member = args[i];
        std::string memberKey = getSetMemberKey(key, member);

        if (!m_lsm->get(memberKey).has_value())
        {
            putKvs.emplace_back(memberKey, getSetMemberValue());
        }
    }

    // 更新集合大小
    auto keyQuery = m_lsm->get(key);
    int setSize = putKvs.size();
    if (keyQuery.has_value())
    {
        auto prevSize = std::stoi(keyQuery.value());
        setSize += prevSize;
    }
    putKvs.emplace_back(key, std::to_string(setSize));

    m_lsm->putBatch(putKvs);

    return ":" + std::to_string(putKvs.size() - 1) + "\r\n";
}

std::string RedisWrapper::redisSrem(std::vector<std::string> &args)
{
    std::string key = args[1];
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireSetClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    rlock.unlock();
    std::unique_lock<std::shared_mutex> lock(m_redisMtx); // 写锁

    std::vector<std::string> delKvs;

    for (size_t i = 2; i < args.size(); ++i)
    {
        std::string member = args[i];
        std::string memberKey = getSetMemberKey(key, member);

        if (m_lsm->get(memberKey).has_value())
        {
            delKvs.emplace_back(memberKey);
        }
    }

    // 更新集合大小
    auto keyQuery = m_lsm->get(key);
    int setSize = -delKvs.size();
    if (keyQuery.has_value())
    {
        auto prevSize = std::stoi(keyQuery.value());
        setSize += prevSize;
    }
    this->m_lsm->put(key, std::to_string(setSize));
    this->m_lsm->removeBatch(delKvs);

    return ":" + std::to_string(delKvs.size()) + "\r\n";
}

std::string RedisWrapper::redisSismember(const std::string &key,
                                         const std::string &member)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireSetClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    std::string memberKey = getSetMemberKey(key, member);
    if (m_lsm->get(memberKey).has_value())
    {
        return ":1\r\n";
    }
    else
    {
        return ":0\r\n";
    }
}

std::string RedisWrapper::redisScard(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireSetClean(key, rlock);

    if (isExpired)
    {
        return ":0\r\n";
    }

    auto keyQuery = m_lsm->get(key);
    if (keyQuery.has_value())
    {
        return ":" + keyQuery.value() + "\r\n";
    }
    else
    {
        return ":0\r\n";
    }
}

std::string RedisWrapper::redisSmembers(const std::string &key)
{
    std::shared_lock<std::shared_mutex> rlock(m_redisMtx); // 读锁
    bool isExpired = expireSetClean(key, rlock);

    if (isExpired)
    {
        return "*0\r\n"; // 空数组
    }

    std::string prefix = getSetMemberPrefix(key);
    auto resultElem = this->m_lsm->lsmItersMonotonyPredicate(
        0, [&prefix](const std::string &elem)
        {
            return -elem.compare(0, prefix.size(), prefix);
        });

    if (!resultElem.has_value())
    {
        return "*0\r\n"; // 空数组
    }

    auto [elemBegin, elemEnd] = resultElem.value();
    std::vector<std::string> members;
    for (; elemBegin != elemEnd; ++elemBegin)
    {
        std::string memberKey = elemBegin->first;
        std::string member = memberKey.substr(prefix.size());
        members.emplace_back(member);
    }

    std::ostringstream oss;
    oss << "*" << members.size() << "\r\n";
    for (const auto &member : members)
    {
        oss << "$" << member.size() << "\r\n"
            << member << "\r\n";
    }
    return oss.str();
}
} // namespace tiny_lsm
