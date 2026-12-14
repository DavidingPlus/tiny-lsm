#ifndef _TINY_LSM_LOGGER_LOGGER_H_INCLUDED_
#define _TINY_LSM_LOGGER_LOGGER_H_INCLUDED_

#include <string>

namespace tiny_lsm
{

void initSpdlogFile();
void resetLogLevel(const std::string &level);

} // namespace tiny_lsm


#endif
