#pragma once

#include <cstdint>
#include <string>

namespace bd {

bool WritePng(const std::string& path, int width, int height, const uint8_t* rgba);

} // namespace bd
