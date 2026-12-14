#ifndef _TINY_LSM_UTILS_STD_FILE_H_INCLUDED_
#define _TINY_LSM_UTILS_STD_FILE_H_INCLUDED_

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace tiny_lsm
{
class StdFile
{

private:

    std::fstream m_file;

    std::filesystem::path m_filename;

public:

    StdFile() {}

    ~StdFile()
    {
        if (m_file.is_open())
        {
            close();
        }
    }

    // 打开文件并映射到内存
    bool open(const std::string &filename, bool create);

    // 创建文件
    bool create(const std::string &filename, std::vector<uint8_t> &buf);

    // 关闭文件
    void close();

    // 获取文件大小
    size_t size();

    // 写入数据
    bool write(size_t offset, const void *data, size_t size);

    // 读取数据
    std::vector<uint8_t> read(size_t offset, size_t length);

    // 同步到磁盘
    bool sync();

    // 删除文件
    bool remove();

    bool truncate(size_t size);
};
} // namespace tiny_lsm


#endif
