#include "utils/std_file.h"
#include "spdlog/spdlog.h"
#include <fstream>
#include <iostream>

#ifdef _WIN32
#include <io.h>
#include <windows.h>

#else
#include <unistd.h>
#endif

namespace tiny_lsm
{

bool StdFile::open(const std::string &filename, bool create)
{
    m_filename = filename;

    if (create)
    {
        m_file.open(filename, std::ios::in | std::ios::out | std::ios::binary |
                                  std::ios::trunc);
    }
    else
    {
        m_file.open(filename, std::ios::in | std::ios::out | std::ios::binary);
    }

    if (!m_file.is_open())
    {
        // 获取具体的错误信息
        int err = errno;
        std::string errorMsg = fmt::format("Failed to open file '{}': {} ({})",
                                           filename, strerror(err), err);

        // 同时输出到日志文件和标准错误
        spdlog::error(errorMsg);
        std::cerr << "[ERROR] " << errorMsg << std::endl;

        return false;
    }

    return true;
}

bool StdFile::create(const std::string &filename, std::vector<uint8_t> &buf)
{
    if (!this->open(filename, true))
    {
        throw std::runtime_error("Failed to open file for writing");
    }
    if (!buf.empty())
    {
        write(0, buf.data(), buf.size());
    }

    return true;
}

void StdFile::close()
{
    if (m_file.is_open())
    {
        sync();
        m_file.close();
    }
}

size_t StdFile::size()
{
    m_file.seekg(0, std::ios::end);
    return m_file.tellg();
}

std::vector<uint8_t> StdFile::read(size_t offset, size_t length)
{
    std::vector<uint8_t> buf(length);
    m_file.seekg(offset, std::ios::beg);
    if (!m_file.read(reinterpret_cast<char *>(buf.data()), length))
    {
        throw std::runtime_error("Failed to read from file");
    }
    return buf;
}

bool StdFile::write(size_t offset, const void *data, size_t size)
{
    m_file.seekg(offset, std::ios::beg);
    m_file.write(static_cast<const char *>(data), size);
    // this->sync();
    return true;
}

bool StdFile::sync()
{
    if (!m_file.is_open())
    {
        return false;
    }
    m_file.flush();
    return m_file.good();
}

bool StdFile::remove()
{
    // 修复类型转换问题
    return std::remove((const char *)m_filename.c_str()) == 0;
}

// TODO: Windows下的文件截断实现目前有问题搁置
#ifndef _WIN32
bool StdFile::truncate(size_t size)
{
    if (m_file.is_open())
        m_file.close();
    int ret = ::truncate(m_filename.c_str(), size);
    m_file.open(m_filename, std::ios::in | std::ios::out | std::ios::binary);
    return ret == 0 && m_file.is_open();
}
#endif
} // namespace tiny_lsm
