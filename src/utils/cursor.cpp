// ...existing code...
#include "utils/cursor.h"
#include "utils/files.h"

namespace tiny_lsm
{

Cursor::Cursor(FileObj *fileObj, size_t offset)
    : m_fileObj(fileObj)
    , m_offset(offset)
{
}

std::vector<uint8_t> Cursor::read(size_t length)
{
    auto data = m_fileObj->readToSlice(m_offset, length);
    m_offset += length;
    return data;
}

bool Cursor::write(const std::vector<uint8_t> &buf)
{
    bool ok =
        m_fileObj->write(m_offset, const_cast<std::vector<uint8_t> &>(buf));
    if (ok)
        m_offset += buf.size();
    return ok;
}

uint8_t Cursor::readUint8()
{
    uint8_t val = m_fileObj->readUint8(m_offset);
    m_offset += sizeof(uint8_t);
    return val;
}

uint16_t Cursor::readUint16()
{
    uint16_t val = m_fileObj->readUint16(m_offset);
    m_offset += sizeof(uint16_t);
    return val;
}

uint32_t Cursor::readUint32()
{
    uint32_t val = m_fileObj->readUint32(m_offset);
    m_offset += sizeof(uint32_t);
    return val;
}

uint64_t Cursor::readUint64()
{
    uint64_t val = m_fileObj->readUint64(m_offset);
    m_offset += sizeof(uint64_t);
    return val;
}

bool Cursor::writeUint8(uint8_t value)
{
    bool ok = m_fileObj->writeUint8(m_offset, value);
    if (ok)
        m_offset += sizeof(uint8_t);
    return ok;
}

bool Cursor::writeUint16(uint16_t value)
{
    bool ok = m_fileObj->writeUint16(m_offset, value);
    if (ok)
        m_offset += sizeof(uint16_t);
    return ok;
}

bool Cursor::writeUint32(uint32_t value)
{
    bool ok = m_fileObj->writeUint32(m_offset, value);
    if (ok)
        m_offset += sizeof(uint32_t);
    return ok;
}

bool Cursor::writeUint64(uint64_t value)
{
    bool ok = m_fileObj->writeUint64(m_offset, value);
    if (ok)
        m_offset += sizeof(uint64_t);
    return ok;
}

size_t Cursor::offset() const
{
    return m_offset;
}

void Cursor::setOffset(size_t offset)
{
    m_offset = offset;
}

} // namespace tiny_lsm
