#ifndef _TINY_LSM_CONFIG_CONFIG_H_INCLUDED_
#define _TINY_LSM_CONFIG_CONFIG_H_INCLUDED_

#include <string>
#include <vector>

// Include the necessary toml11 header
// Assuming a common setup where you include the main header:

namespace tiny_lsm
{

class TomlConfig
{

private:

    std::string m_configFilePath; // 记录配置文件路径

    // --- LSM Core ---
    long long m_lsmTolMemSizeLimit;

    long long m_lsmPerMemSizeLimit;

    int m_lsmBlockSize;

    int m_lsmSstLevelRatio;

    // --- LSM Cache ---
    int m_lsmBlockCacheCapacity;

    int m_lsmBlockCacheK;

    // --- Redis Headers/Separators ---
    std::string m_redisExpireHeader;

    std::string m_redisHashValuePreffix;

    std::string m_redisFieldPrefix;

    char m_redisFieldSeparator;

    char m_redisListSeparator;

    std::string m_redisSortedSetPrefix;

    int m_redisSortedSetScoreLen;

    std::string m_redisSetPrefix;

    // --- Bloom Filter ---
    int m_bloomFilterExpectedSize;

    double m_bloomFilterExpectedErrorRate;

    // --- WiscKey ---
    size_t m_wisckeyValueThreshold = 0;

    // Private method to set default values
    void setDefaultValues();

    // Constructor
    TomlConfig(const std::string &filePath);

    // Method to load configuration from a TOML file
    // Returns true on success, false on failure (e.g., file not found, parse
    // error)
    bool loadFromFile(const std::string &filePath);

    bool saveToFile(const std::string &filePath);

public:

    ~TomlConfig();

    // --- Getter Methods ---
    // Declare all your getter methods here
    long long getLsmTolMemSizeLimit() const;

    long long getLsmPerMemSizeLimit() const;

    int getLsmBlockSize() const;

    int getLsmSstLevelRatio() const;

    int getLsmBlockCacheCapacity() const;

    int getLsmBlockCacheK() const;

    const std::string &getRedisExpireHeader() const;

    const std::string &getRedisHashValuePreffix() const;

    const std::string &getRedisFieldPrefix() const;

    char getRedisFieldSeparator() const;

    char getRedisListSeparator() const;

    const std::string &getRedisSortedSetPrefix() const;

    int getRedisSortedSetScoreLen() const;

    const std::string &getRedisSetPrefix() const;

    int getBloomFilterExpectedSize() const;

    double getBloomFilterExpectedErrorRate() const;

    size_t getWisckeyValueThreshold() const;

    static const TomlConfig &
    getInstance(const std::string &configPath = "config.toml");

    // for debug
    void modifyLsmTolMemSizeLimit(long long one);

    void modifyLsmPerMemSizeLimit(long long one);

    void modifyLsmBlockSize(int one);
};
} // namespace tiny_lsm


#endif
