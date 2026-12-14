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

namespace {

float ToDrawable(float window_coord, int window_span, int drawable_span) {
  if (window_span <= 0 || drawable_span <= 0) {
    return window_coord;
  }
  return window_coord * static_cast<float>(drawable_span) / static_cast<float>(window_span);
}

float ToWindow(float drawable_coord, int window_span, int drawable_span) {
  if (window_span <= 0 || drawable_span <= 0) {
    return drawable_coord;
  }
  return drawable_coord * static_cast<float>(window_span) / static_cast<float>(drawable_span);
}

int ViewScale(const ViewTransform& view) { return view.dest.scale > 0 ? view.dest.scale : 1; }

} // namespace

LogicalPoint WindowToLogical(float window_x, float window_y, const ViewTransform& view) {
  const float drawable_x = ToDrawable(window_x, view.window_w, view.drawable_w);
  const float drawable_y = ToDrawable(window_y, view.window_h, view.drawable_h);
  const float scale = static_cast<float>(ViewScale(view));
  LogicalPoint point;
  point.x = (drawable_x - static_cast<float>(view.dest.x)) / scale;
  point.y = (drawable_y - static_cast<float>(view.dest.y)) / scale;
  return point;
}

LogicalPoint LogicalToWindow(float logical_x, float logical_y, const ViewTransform& view) {
  const float scale = static_cast<float>(ViewScale(view));
  const float drawable_x = logical_x * scale + static_cast<float>(view.dest.x);
  const float drawable_y = logical_y * scale + static_cast<float>(view.dest.y);
  LogicalPoint point;
  point.x = ToWindow(drawable_x, view.window_w, view.drawable_w);
  point.y = ToWindow(drawable_y, view.window_h, view.drawable_h);
  return point;
}

} // namespace bd
