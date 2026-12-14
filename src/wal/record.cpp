// src/wal/record.cpp

#include "wal/record.h"
#include <cstddef>
#include <cstring>

namespace tiny_lsm
{

Record Record::createRecord(uint64_t trancId)
{
    Record record;
    record.m_operationType = OperationType::OP_CREATE;
    record.m_trancId = trancId;
    record.m_recordLen = sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t);
    return record;
}

Record Record::commitRecord(uint64_t trancId)
{
    Record record;
    record.m_operationType = OperationType::OP_COMMIT;
    record.m_trancId = trancId;
    record.m_recordLen = sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t);
    return record;
}

Record Record::rollbackRecord(uint64_t trancId)
{
    Record record;
    record.m_operationType = OperationType::OP_ROLLBACK;
    record.m_trancId = trancId;
    record.m_recordLen = sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t);
    return record;
}

Record Record::putRecord(uint64_t trancId, const std::string &key,
                         const std::string &value)
{
    Record record;
    record.m_operationType = OperationType::OP_PUT;
    record.m_trancId = trancId;
    record.m_key = key;
    record.m_value = value;
    record.m_recordLen = sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t) +
                         sizeof(uint16_t) + key.size() + sizeof(uint16_t) +
                         value.size();
    return record;
}

Record Record::deleteRecord(uint64_t trancId, const std::string &key)
{
    Record record;
    record.m_operationType = OperationType::OP_DELETE;
    record.m_trancId = trancId;
    record.m_key = key;
    record.m_recordLen = sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t) +
                         sizeof(uint16_t) + key.size();
    return record;
}

std::vector<uint8_t> Record::encode() const
{
    std::vector<uint8_t> record;

    size_t keyOffset = sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t);
    // 记录长度本身(16) + 事务id(64) +
    // 操作类型(8), 固有的编码部分

    record.resize(m_recordLen, 0);

    // 编码 record_len
    std::memcpy(record.data(), &m_recordLen, sizeof(uint16_t));

    // 编码 tranc_id
    std::memcpy(record.data() + sizeof(uint16_t), &m_trancId, sizeof(uint64_t));

    // 编码 operation_type
    auto typeByte = static_cast<uint8_t>(m_operationType);
    std::memcpy(record.data() + sizeof(uint16_t) + sizeof(uint64_t), &typeByte,
                sizeof(uint8_t));

    if (this->m_operationType == OperationType::OP_PUT)
    {
        uint16_t keyLen = m_key.size();
        std::memcpy(record.data() + keyOffset, &keyLen, sizeof(uint16_t));
        std::memcpy(record.data() + keyOffset + sizeof(uint16_t), m_key.data(),
                    m_key.size());

        size_t valueOffset = keyOffset + sizeof(uint16_t) + m_key.size();

        uint16_t valueLen = m_value.size();
        std::memcpy(record.data() + valueOffset, &valueLen, sizeof(uint16_t));
        std::memcpy(record.data() + valueOffset + sizeof(uint16_t), m_value.data(),
                    m_value.size());
    }
    else if (this->m_operationType == OperationType::OP_DELETE)
    {
        uint16_t keyLen = m_key.size();
        std::memcpy(record.data() + keyOffset, &keyLen, sizeof(uint16_t));
        std::memcpy(record.data() + keyOffset + sizeof(uint16_t), m_key.data(),
                    m_key.size());
    }

    return record;
}

std::vector<Record> Record::decode(const std::vector<uint8_t> &data)
{
    if (data.size() < sizeof(uint16_t) + sizeof(uint64_t) + sizeof(uint8_t))
    {
        return {};
    }

    std::vector<Record> records;
    size_t pos = 0;

    while (pos < data.size())
    {
        // 读取 record_len
        uint16_t recordLen;
        std::memcpy(&recordLen, data.data() + pos, sizeof(uint16_t));
        pos += sizeof(uint16_t);

        // 检查数据长度是否足够
        if (data.size() < recordLen)
        {
            throw std::runtime_error("Data length does not match record length");
        }

        // 读取 tranc_id
        uint64_t trancId;
        std::memcpy(&trancId, data.data() + pos, sizeof(uint64_t));
        pos += sizeof(uint64_t);

        // 读取 operation_type
        uint8_t opType = data[pos++];
        OperationType operationType = static_cast<OperationType>(opType);

        Record record;
        record.m_trancId = trancId;
        record.m_operationType = operationType;
        record.m_recordLen = recordLen;

        if (operationType == OperationType::OP_PUT)
        {
            // 读取 key_len
            uint16_t keyLen;
            std::memcpy(&keyLen, data.data() + pos, sizeof(uint16_t));
            pos += sizeof(uint16_t);

            // 读取 key
            record.m_key = std::string(
                reinterpret_cast<const char *>(data.data() + pos), keyLen);
            pos += keyLen;

            // 读取 value_len
            uint16_t valueLen;
            std::memcpy(&valueLen, data.data() + pos, sizeof(uint16_t));
            pos += sizeof(uint16_t);

            // 读取 value
            record.m_value = std::string(
                reinterpret_cast<const char *>(data.data() + pos), valueLen);
            pos += valueLen;
        }
        else if (operationType == OperationType::OP_DELETE)
        {
            // 读取 key_len
            uint16_t keyLen;
            std::memcpy(&keyLen, data.data() + pos, sizeof(uint16_t));
            pos += sizeof(uint16_t);

            // 读取 key
            record.m_key = std::string(
                reinterpret_cast<const char *>(data.data() + pos), keyLen);
            pos += keyLen;
        }

        records.push_back(record);
    }
    return records;
}

void Record::print() const
{
    std::cout << "Record: tranc_id=" << m_trancId
              << ", operation_type=" << static_cast<int>(m_operationType)
              << ", key=" << m_key << ", value=" << m_value << std::endl;
}

bool Record::operator==(const Record &other) const
{
    if (m_trancId != other.m_trancId ||
        m_operationType != other.m_operationType)
    {
        return false;
    }

    // 不需要 key 和 value 比较的情况
    if (m_operationType == OperationType::OP_CREATE ||
        m_operationType == OperationType::OP_COMMIT ||
        m_operationType == OperationType::OP_ROLLBACK)
    {
        return true;
    }

    // 需要 key 比较的情况
    if (m_operationType == OperationType::OP_DELETE)
    {
        return m_key == other.m_key;
    }

    // 需要 key 和 value 比较的情况
    return m_key == other.m_key && m_value == other.m_value;
}

bool Record::operator!=(const Record &other) const
{
    return !(*this == other);
}
} // namespace tiny_lsm
