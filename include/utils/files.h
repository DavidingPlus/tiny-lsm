#ifndef _TINY_LSM_UTILS_FILES_H_INCLUDED_
#define _TINY_LSM_UTILS_FILES_H_INCLUDED_

#include "mmap_file.h"
#include "std_file.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace tiny_lsm
{

class Cursor;

class FileObj
{

private:

    std::unique_ptr<StdFile> m_file;

public:

    FileObj();

    ~FileObj();

    // 移动构造函数和赋值运算符
    FileObj(FileObj &&other) noexcept;

    FileObj &operator=(FileObj &&other) noexcept;

    // 文件操作方法
    size_t size() const;

    void delFile();

// TODO: Windows下的文件截断实现目前有问题搁置
#ifndef _WIN32

    bool truncate(size_t offset);
#endif

    void close();

    // 文件创建和打开
    static FileObj createAndWrite(const std::string &path,
                                  std::vector<uint8_t> buf);

    static FileObj open(const std::string &path, bool create = false);

    // 读取方法
    std::vector<uint8_t> readToSlice(size_t offset, size_t length);

    uint8_t readUint8(size_t offset);

    uint16_t readUint16(size_t offset);

    uint32_t readUint32(size_t offset);

    uint64_t readUint64(size_t offset);

    // 写入方法
    bool write(size_t offset, std::vector<uint8_t> &buf);

    bool writeInt(size_t offset, int value);

    bool writeUint8(size_t offset, uint8_t value);

    bool writeUint16(size_t offset, uint16_t value);

    bool writeUint32(size_t offset, uint32_t value);

    bool writeUint64(size_t offset, uint64_t value);

    // 追加写入方法
    bool append(std::vector<uint8_t> &buf);

    bool appendInt(int value);

    bool appendUint8(uint8_t value);

    bool appendUint16(uint16_t value);

    bool appendUint32(uint32_t value);

    bool appendUint64(uint64_t value);

    // 同步文件
    bool sync();

    // 获取游标
    Cursor getCursor(FileObj &fileObj);
};

} // namespace tiny_lsm


#endif
