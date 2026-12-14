#include "spdlog/sinks/rotating_file_sink.h"
#include "spdlog/spdlog.h"

namespace tiny_lsm
{

// 定义一个 once_flag
// std::once_flag 是一个只能用在 std::call_once 中的标志变量
std::once_flag spdlog_init_flag;

void initSpdlogFile()
{
    std::call_once(spdlog_init_flag, []()
                   {
                       auto maxSize = 1048576 * 5;
                       auto maxFiles = 3;
                       auto logger = spdlog::rotating_logger_mt("Tiny-Lsm", "logs/tiny_lsm.log",
                                                                maxSize, maxFiles);
                       spdlog::set_default_logger(logger);
                       spdlog::set_level(spdlog::level::debug);

                       spdlog::info("spdlog initialized");
                   });
}

void resetLogLevel(const std::string &level)
{
    auto logLevel = spdlog::level::from_str(level);

    spdlog::set_level(logLevel);
}
} // namespace tiny_lsm
