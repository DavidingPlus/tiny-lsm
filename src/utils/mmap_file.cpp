#ifndef _WIN32
#include "utils/mmap_file.h"
#include <cstdint>
#include <errno.h>
#include <stdexcept>
#include <string.h>
#include <sys/stat.h>
#include <vector>

namespace tiny_lsm
{

bool MmapFile::open(const std::string &filename, bool create)
{
    m_filename = filename;

    // 打开或创建文件
    int flags = O_RDWR;
    if (create)
    {
        flags |= O_CREAT;
    }

    m_fd = ::open(filename.c_str(), flags, 0644);
    if (m_fd == -1)
    {
        return false;
    }

    // 获取文件大小
    struct stat st;
    if (fstat(m_fd, &st) == -1)
    {
        close();
        return false;
    }
    m_fileSize = st.st_size;

    // 映射文件
    if (m_fileSize > 0)
    {
        m_mappedData =
            mmap(nullptr, m_fileSize, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
        if (m_mappedData == MAP_FAILED)
        {
            close();
            return false;
        }
    }

    return true;
}

bool MmapFile::create(const std::string &filename, const std::vector<uint8_t> &buf)
{
    // 创建文件，设置大小并映射到内存
    if (!createAndMap(filename, buf.size()))
    {
        // throw std::runtime_error("Failed to create or wrte file: " + filename);
        return false;
    }

    // 写入数据
    memcpy(this->data(), buf.data(), buf.size());
    this->sync();
    return true;
}

void MmapFile::close()
{
    if (m_mappedData != nullptr && m_mappedData != MAP_FAILED)
    {
        munmap(m_mappedData, m_fileSize);
        m_mappedData = nullptr;
    }

    if (m_fd != -1)
    {
        ::close(m_fd);
        m_fd = -1;
    }

    m_fileSize = 0;
}

bool MmapFile::write(size_t offset, const void *data, size_t size)
{
    // 调整文件大小以包含 offset + size
    size_t newSize = offset + size;
    if (ftruncate(m_fd, newSize) == -1)
    {
        return false;
    }

    // 如果已经映射，先解除映射
    if (m_mappedData != nullptr && m_mappedData != MAP_FAILED)
    {
        munmap(m_mappedData, m_fileSize);
    }

    // 重新映射
    m_fileSize = newSize;
    m_mappedData =
        mmap(nullptr, newSize, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (m_mappedData == MAP_FAILED)
    {
        m_mappedData = nullptr;
        return false;
    }

    // 写入数据
    memcpy(static_cast<uint8_t *>(m_mappedData) + offset, data, size);
    this->sync();
    return true;
}

std::vector<uint8_t> MmapFile::read(size_t offset, size_t length)
{
    // 从映射的内存中复制数据
    // 创建结果vector
    // 创建结果vector
    std::vector<uint8_t> result(length);

    // 从映射的内存中复制数据
    const uint8_t *data = static_cast<const uint8_t *>(this->data());
    memcpy(result.data(), data + offset, length);

    return result;
}

bool MmapFile::sync()
{
    if (m_mappedData != nullptr && m_mappedData != MAP_FAILED)
    {
        return msync(m_mappedData, m_fileSize, MS_SYNC) == 0;
    }
    return true;
}

// ********************* private *********************

bool MmapFile::createAndMap(const std::string &path, size_t size)
{
    // 创建并打开文件
    m_fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (m_fd == -1)
    {
        return false;
    }

    // 先调整文件大小
    if (ftruncate(m_fd, size) == -1)
    {
        close();
        return false;
    }

    // 映射与文件大小相同的空间
    m_mappedData =
        mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (m_mappedData == MAP_FAILED)
    {
        close();
        return false;
    }

    m_fileSize = size;
    return true;
}

bool MmapFile::truncate(size_t size)
{
    // 解除原有映射
    if (m_mappedData != nullptr && m_mappedData != MAP_FAILED)
    {
        munmap(m_mappedData, m_fileSize);
        m_mappedData = nullptr;
    }

    // 调整文件大小
    if (ftruncate(m_fd, size) == -1)
    {
        return false;
    }

    // 重新映射
    if (size > 0)
    {
        m_mappedData =
            mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
        if (m_mappedData == MAP_FAILED)
        {
            m_mappedData = nullptr;
            return false;
        }
    }
    else
    {
        m_mappedData = nullptr;
    }

    m_fileSize = size;
    return true;
}

} // namespace tiny_lsm
#endif
