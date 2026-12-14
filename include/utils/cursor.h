#ifndef _TINY_LSM_UTILS_CURSOR_H_INCLUDED_
#define _TINY_LSM_UTILS_CURSOR_H_INCLUDED_

// ...existing code...

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tiny_lsm
{

class FileObj;

class Cursor
{

public:

    explicit Cursor(FileObj *fileObj, size_t offset = 0);

    std::vector<uint8_t> read(size_t length);

    bool write(const std::vector<uint8_t> &buf);

    uint8_t readUint8();

    uint16_t readUint16();

    uint32_t readUint32();

    uint64_t readUint64();

    bool writeUint8(uint8_t value);

    bool writeUint16(uint16_t value);

    bool writeUint32(uint32_t value);

    bool writeUint64(uint64_t value);

    size_t offset() const;

    void setOffset(size_t offset);

private:

    FileObj *m_fileObj;

    size_t m_offset;
};

} // namespace tiny_lsm

// ...existing code...


#endif
