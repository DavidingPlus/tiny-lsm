#ifndef _TINY_LSM_LOGGER_LOGGER_H_
#define _TINY_LSM_LOGGER_LOGGER_H_

#include <string>

namespace tiny_lsm
{

void initSpdlogFile();
void resetLogLevel(const std::string &level);

} // namespace tiny_lsm


#endif
