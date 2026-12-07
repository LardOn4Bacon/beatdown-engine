#pragma once

#include "engine/color.hpp"

#include <cstdint>
#include <vector>

namespace bd {

class Framebuffer {
 public:
  Framebuffer(int width, int height);

  int width() const { return width_; }
  int height() const { return height_; }
  int pitch() const { return pitch_; }
  const uint8_t* pixels() const { return pixels_.data(); }
  uint8_t* pixels() { return pixels_.data(); }

  void Clear(Color color);
  void FillRect(int x, int y, int w, int h, Color color);
  void StrokeRect(int x, int y, int w, int h, Color color, int thickness);
  Color At(int x, int y) const;

 private:
  int width_ = 0;
  int height_ = 0;
  int pitch_ = 0;
  std::vector<uint8_t> pixels_;
};

} // namespace bd
