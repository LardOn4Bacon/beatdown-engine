#pragma once

#include <iostream>
#include <string_view>

namespace bd {

inline void Log(std::string_view message) {
  std::cerr << "[beatdown] " << message << '\n';
}

} // namespace bd
