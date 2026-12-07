#include "engine/scale.hpp"

namespace bd {

ScaleResult IntegerScale(int window_w, int window_h, int base_w, int base_h) {
  ScaleResult result;
  result.scale = 1;
  result.w = base_w;
  result.h = base_h;
  result.x = 0;
  result.y = 0;
  if (window_w <= 0 || window_h <= 0 || base_w <= 0 || base_h <= 0) {
    return result;
  }
  const int sx = window_w / base_w;
  const int sy = window_h / base_h;
  int scale = sx < sy ? sx : sy;
  if (scale < 1) {
    scale = 1;
  }
  result.scale = scale;
  result.w = base_w * scale;
  result.h = base_h * scale;
  result.x = (window_w - result.w) / 2;
  result.y = (window_h - result.h) / 2;
  return result;
}

} // namespace bd
