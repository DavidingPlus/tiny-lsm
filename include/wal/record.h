#ifndef _TINY_LSM_WAL_RECORD_H_INCLUDED_
#define _TINY_LSM_WAL_RECORD_H_INCLUDED_

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace tiny_lsm
{

enum class OperationType
{
    OP_CREATE,
    OP_COMMIT,
    OP_ROLLBACK,
    OP_PUT,
    OP_DELETE,
};

class Record
{

private:

    Record() = default;

public:

    static Record createRecord(uint64_t trancId);

    static Record commitRecord(uint64_t trancId);

    static Record rollbackRecord(uint64_t trancId);

    static Record putRecord(uint64_t trancId, const std::string &key,
                            const std::string &value);

    static Record deleteRecord(uint64_t trancId, const std::string &key);

    std::vector<uint8_t> encode() const;

    static std::vector<Record> decode(const std::vector<uint8_t> &data);

    uint64_t getTrancId() const { return m_trancId; }

    OperationType getOperationType() const { return m_operationType; }

    std::string getKey() const { return m_key; }

    std::string getValue() const { return m_value; }

    void print() const;

    bool operator==(const Record &other) const;

    bool operator!=(const Record &other) const;

private:

    uint64_t m_trancId;

    OperationType m_operationType;

    std::string m_key;

    std::string m_value;

    uint16_t m_recordLen;
};
} // namespace tiny_lsm


#endif
