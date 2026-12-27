#include "engine/framebuffer.hpp"

#include <algorithm>
#include <cstdint>

namespace bd {

Framebuffer::Framebuffer(int width, int height)
    : width_(width), height_(height), pitch_(width * 4), pixels_(static_cast<size_t>(width * height * 4), 0) {}

void Framebuffer::Clear(Color color) {
  FillRect(0, 0, width_, height_, color);
}

void Framebuffer::FillRect(int x, int y, int w, int h, Color color) {
  if (w <= 0 || h <= 0 || width_ <= 0 || height_ <= 0) {
    return;
  }
  const int x0 = std::max(0, x);
  const int y0 = std::max(0, y);
  const int x1 = std::min(width_, x + w);
  const int y1 = std::min(height_, y + h);
  if (x0 >= x1 || y0 >= y1) {
    return;
  }
  const uint32_t packed = static_cast<uint32_t>(color.r) | (static_cast<uint32_t>(color.g) << 8) |
                          (static_cast<uint32_t>(color.b) << 16) | (static_cast<uint32_t>(color.a) << 24);
  for (int yy = y0; yy < y1; ++yy) {
    uint8_t* row = pixels_.data() + static_cast<size_t>(yy * pitch_ + x0 * 4);
    for (int xx = x0; xx < x1; ++xx) {
      *reinterpret_cast<uint32_t*>(row) = packed;
      row += 4;
    }
  }
}

void Framebuffer::StrokeRect(int x, int y, int w, int h, Color color, int thickness) {
  if (w < 0) {
    x += w;
    w = -w;
  }
  if (h < 0) {
    y += h;
    h = -h;
  }
  if (thickness < 1) {
    thickness = 1;
  }
  FillRect(x, y, w, thickness, color);
  FillRect(x, y + h - thickness, w, thickness, color);
  FillRect(x, y, thickness, h, color);
  FillRect(x + w - thickness, y, thickness, h, color);
}

Color Framebuffer::At(int x, int y) const {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return {};
  }
  const uint8_t* p = pixels_.data() + static_cast<size_t>(y * pitch_ + x * 4);
  return Color{p[0], p[1], p[2], p[3]};
}

} // namespace bd
