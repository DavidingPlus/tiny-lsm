#include "config/config.h"
#include "spdlog/spdlog.h"
#include <iostream>
#include <toml.hpp>

namespace tiny_lsm
{

// Private helper to set all default values
void TomlConfig::setDefaultValues()
{
    // --- LSM Core ---
    m_lsmTolMemSizeLimit = 67108864; // Default: 64 * 1024 * 1024
    m_lsmPerMemSizeLimit = 4194304;  // Default: 4 * 1024 * 1024
    m_lsmBlockSize = 32768;          // Default: 32 * 1024
    m_lsmSstLevelRatio = 4;          // Default: 4

    // --- LSM Cache ---
    m_lsmBlockCacheCapacity = 1024; // Default: 1024
    m_lsmBlockCacheK = 8;           // Default: 8

    // --- Redis Headers/Separators ---
    m_redisExpireHeader = "REDIS_EXPIRE_";
    m_redisHashValuePreffix = "REDIS_HASH_VALUE_";
    m_redisFieldPrefix = "REDIS_FIELD_";
    m_redisFieldSeparator = '$';
    m_redisListSeparator = '#';
    m_redisSortedSetPrefix = "REDIS_SORTED_SET_";
    m_redisSortedSetScoreLen = 32;
    m_redisSetPrefix = "REDIS_SET_";

    // --- Bloom Filter ---
    m_bloomFilterExpectedSize = 65536;
    m_bloomFilterExpectedErrorRate = 0.1;

    // --- WiscKey ---
    m_wisckeyValueThreshold = 0;
}

//////////////////////////////////////////////////////////////////
// for debug/test
void TomlConfig::modifyLsmTolMemSizeLimit(long long one)
{
    m_lsmTolMemSizeLimit = one;
}

void TomlConfig::modifyLsmBlockSize(int one)
{
    m_lsmBlockSize = one;
}

void TomlConfig::modifyLsmPerMemSizeLimit(long long one)
{
    m_lsmPerMemSizeLimit = one;
}

//////////////////////////////////////////////////////////////////

// Constructor implementation
TomlConfig::TomlConfig(const std::string &filePath)
    : m_configFilePath(filePath)
{
    // Initialize member variables with default values upon creation
    if (filePath.empty())
    {
        setDefaultValues();
    }
    else
    {
        // Load configuration from the specified file
        try
        {
            loadFromFile(filePath);
        }
        catch (const std::exception &err)
        {
            std::cerr << "Error loading configuration: " << err.what() << std::endl;
            setDefaultValues();
        }
    }
}

// Method to load configuration from a TOML file implementation
bool TomlConfig::loadFromFile(const std::string &filePath)
{
    // Reset to defaults before loading to ensure a clean state
    setDefaultValues();

    try
    {
        // Use toml::parse_file to load and parse the TOML file
        auto config = toml::parse(filePath);

        // --- Load LSM Core ---
        // Use value_or to get the value or the current default if the key or table
        // is missing
        auto coreConfig = config["lsm"]["core"];

        m_lsmTolMemSizeLimit =
            coreConfig.at("LSM_TOL_MEM_SIZE_LIMIT").as_integer();
        m_lsmPerMemSizeLimit =
            coreConfig.at("LSM_PER_MEM_SIZE_LIMIT").as_integer();
        m_lsmBlockSize = coreConfig.at("LSM_BLOCK_SIZE").as_integer();
        m_lsmSstLevelRatio = coreConfig.at("LSM_SST_LEVEL_RATIO").as_integer();

        // --- Load LSM Cache ---
        auto cacheConfig = config["lsm"]["cache"];

        m_lsmBlockCacheCapacity =
            cacheConfig.at("LSM_BLOCK_CACHE_CAPACITY").as_integer();
        m_lsmBlockCacheK = cacheConfig.at("LSM_BLOCK_CACHE_K").as_integer();

        // --- Load Redis Headers/Separators ---
        auto redisConfig = config["redis"];

        m_redisExpireHeader = redisConfig.at("REDIS_EXPIRE_HEADER").as_string();
        m_redisHashValuePreffix =
            redisConfig.at("REDIS_HASH_VALUE_PREFFIX").as_string();
        m_redisFieldPrefix = redisConfig.at("REDIS_FIELD_PREFIX").as_string();

        m_redisFieldSeparator =
            redisConfig.at("REDIS_FIELD_SEPARATOR").as_string()[0];

        m_redisListSeparator =
            redisConfig.at("REDIS_LIST_SEPARATOR").as_string()[0];

        m_redisSortedSetPrefix =
            redisConfig.at("REDIS_SORTED_SET_PREFIX").as_string();

        m_redisSortedSetScoreLen =
            redisConfig.at("REDIS_SORTED_SET_SCORE_LEN").as_integer();

        m_redisSetPrefix = redisConfig.at("REDIS_SET_PREFIX").as_string();

        // --- Load Bloom Filter ---
        auto bloomConfig = config["bloom_filter"];

        m_bloomFilterExpectedSize =
            bloomConfig.at("BLOOM_FILTER_EXPECTED_SIZE").as_integer();

        m_bloomFilterExpectedErrorRate =
            bloomConfig.at("BLOOM_FILTER_EXPECTED_ERROR_RATE").as_floating();

        // --- Load WiscKey ---
        try
        {
            auto wisckeyConfig = config["lsm"]["wisckey"];
            m_wisckeyValueThreshold = static_cast<size_t>(
                wisckeyConfig.at("WISCKEY_VALUE_THRESHOLD").as_integer());
        }
        catch (...)
        {
            // Section missing — keep default of 0 (disabled)
        }

        spdlog::info("Configuration loaded successfully from {}", filePath);
        return true;
    }
    catch (const std::exception &err)
    {
        // Handle other potential exceptions
        std::cerr
            << "An unexpected error occurred while loading configuration from "
            << filePath << ": " << err.what() << std::endl;
        // Configuration remains at default values
        return false; // Loading failed
    }
}

// --- Getter Methods Implementations ---

long long TomlConfig::getLsmTolMemSizeLimit() const
{
    return m_lsmTolMemSizeLimit;
}

long long TomlConfig::getLsmPerMemSizeLimit() const
{
    return m_lsmPerMemSizeLimit;
}

int TomlConfig::getLsmBlockSize() const
{
    return m_lsmBlockSize;
}

int TomlConfig::getLsmSstLevelRatio() const
{
    return m_lsmSstLevelRatio;
}

int TomlConfig::getLsmBlockCacheCapacity() const
{
    return m_lsmBlockCacheCapacity;
}

int TomlConfig::getLsmBlockCacheK() const
{
    return m_lsmBlockCacheK;
}

const std::string &TomlConfig::getRedisExpireHeader() const
{
    return m_redisExpireHeader;
}

const std::string &TomlConfig::getRedisHashValuePreffix() const
{
    return m_redisHashValuePreffix;
}

const std::string &TomlConfig::getRedisFieldPrefix() const
{
    return m_redisFieldPrefix;
}

char TomlConfig::getRedisFieldSeparator() const
{
    return m_redisFieldSeparator;
}

char TomlConfig::getRedisListSeparator() const
{
    return m_redisListSeparator;
}

const std::string &TomlConfig::getRedisSortedSetPrefix() const
{
    return m_redisSortedSetPrefix;
}

int TomlConfig::getRedisSortedSetScoreLen() const
{
    return m_redisSortedSetScoreLen;
}

const std::string &TomlConfig::getRedisSetPrefix() const
{
    return m_redisSetPrefix;
}

int TomlConfig::getBloomFilterExpectedSize() const
{
    return m_bloomFilterExpectedSize;
}

double TomlConfig::getBloomFilterExpectedErrorRate() const
{
    return m_bloomFilterExpectedErrorRate;
}

size_t TomlConfig::getWisckeyValueThreshold() const
{
    return m_wisckeyValueThreshold;
}

const TomlConfig &TomlConfig::getInstance(const std::string &configPath)
{
    // 静态实例确保只创建一次
    static const TomlConfig kInstance([&]() -> std::string
                                      {
                                          // 检查文件是否存在且可读
                                          std::ifstream file(configPath);
                                          if (file.good())
                                          {
                                              return configPath;
                                          }
                                          else
                                          {
                                              std::cerr << "Config file not found or unreadable: " << configPath
                                                        << ", using default configuration" << std::endl;
                                              return "config.toml"; // 使用空路径初始化默认配置
                                          }
                                      }());
    return kInstance;
}

TomlConfig::~TomlConfig()
{
    // 如果配置文件不存在，则持久化当前配置
    if (!m_configFilePath.empty())
    {
        std::ifstream file(m_configFilePath);
        if (!file.good())
        {
            saveToFile(m_configFilePath);
        }
    }
}

// 在config.cpp中添加saveToFile方法实现
bool TomlConfig::saveToFile(const std::string &filePath)
{
    try
    {
        // 创建TOML表格结构
        toml::table config;

        // --- LSM Core ---
        config["lsm"]["core"]["LSM_TOL_MEM_SIZE_LIMIT"] = m_lsmTolMemSizeLimit;
        config["lsm"]["core"]["LSM_PER_MEM_SIZE_LIMIT"] = m_lsmPerMemSizeLimit;
        config["lsm"]["core"]["LSM_BLOCK_SIZE"] = m_lsmBlockSize;
        config["lsm"]["core"]["LSM_SST_LEVEL_RATIO"] = m_lsmSstLevelRatio;

        // --- LSM Cache ---
        config["lsm"]["cache"]["LSM_BLOCK_CACHE_CAPACITY"] =
            m_lsmBlockCacheCapacity;
        config["lsm"]["cache"]["LSM_BLOCK_CACHE_K"] = m_lsmBlockCacheK;

        // --- Redis Headers/Separators ---
        config["redis"]["REDIS_EXPIRE_HEADER"] = m_redisExpireHeader;
        config["redis"]["REDIS_HASH_VALUE_PREFFIX"] = m_redisHashValuePreffix;
        config["redis"]["REDIS_FIELD_PREFIX"] = m_redisFieldPrefix;
        config["redis"]["REDIS_FIELD_SEPARATOR"] =
            std::string(1, m_redisFieldSeparator);
        config["redis"]["REDIS_LIST_SEPARATOR"] =
            std::string(1, m_redisListSeparator);
        config["redis"]["REDIS_SORTED_SET_PREFIX"] = m_redisSortedSetPrefix;
        config["redis"]["REDIS_SORTED_SET_SCORE_LEN"] = m_redisSortedSetScoreLen;
        config["redis"]["REDIS_SET_PREFIX"] = m_redisSetPrefix;

        // --- Bloom Filter ---
        config["bloom_filter"]["BLOOM_FILTER_EXPECTED_SIZE"] =
            m_bloomFilterExpectedSize;
        config["bloom_filter"]["BLOOM_FILTER_EXPECTED_ERROR_RATE"] =
            m_bloomFilterExpectedErrorRate;

        // 写入到文件
        std::ofstream outFile(filePath);
        if (outFile.is_open())
        {
            const toml::value kConfigValue(config);
            // 使用 toml::format 将 table 转换为字符串形式
            std::string configStr = toml::format(kConfigValue);
            outFile << configStr;
            outFile.close();
            spdlog::info("Configuration saved successfully to {}", filePath);
            return true;
        }
        else
        {
            spdlog::error("Failed to open file for writing: {}", filePath);

            return false;
        }
    }
    catch (const std::exception &err)
    {
        spdlog::error("An error occurred while saving configuration to {}: {}",
                      filePath, err.what());
        return false;
    }
}
} // namespace tiny_lsm
