#pragma once

#include "engine/color.hpp"
#include "engine/framebuffer.hpp"

#include <string_view>

namespace bd {

int TextWidth(std::string_view text, int scale);
void DrawText(Framebuffer& fb, int x, int y, std::string_view text, Color color, int scale);

} // namespace bd
