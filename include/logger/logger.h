#ifndef TINY_LSM_LOGGER_LOGGER_H_INCLUDED
#define TINY_LSM_LOGGER_LOGGER_H_INCLUDED

#include <string>

namespace tiny_lsm
{

void initSpdlogFile();
void resetLogLevel(const std::string &level);

} // namespace tiny_lsm


#endif
