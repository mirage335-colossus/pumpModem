#pragma once
#include <source_location>
#include <stdexcept>
#include <string>

namespace time_test {
// Checks must also execute in Release builds.
inline void require(bool value,const std::source_location line=std::source_location::current()) {
    if(!value)throw std::runtime_error(std::string(line.file_name())+":"+std::to_string(line.line())+" check failed");
}
}
