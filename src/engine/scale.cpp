#include "engine/scale.hpp"

#include <algorithm>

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

ScaleResult ScaleForMode(int window_w, int window_h, int base_w, int base_h, int mode) {
  const ScaleResult fit = IntegerScale(window_w, window_h, base_w, base_h);
  if (mode <= 0) {
    return fit;
  }
  int scale = mode;
  if (window_w > 0 && window_h > 0 && base_w > 0 && base_h > 0) {
    const int cap = std::min(window_w / base_w, window_h / base_h);
    if (cap >= 1 && scale > cap) {
      scale = cap;
    }
  }
  if (scale < 1) {
    scale = 1;
  }
  ScaleResult result;
  result.scale = scale;
  result.w = base_w * scale;
  result.h = base_h * scale;
  result.x = window_w > result.w ? (window_w - result.w) / 2 : 0;
  result.y = window_h > result.h ? (window_h - result.h) / 2 : 0;
  return result;
}

} // namespace bd
