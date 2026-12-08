#pragma once

namespace bd {

struct ScaleResult {
  int scale = 1;
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

// Integer scale of a base resolution onto a window. The destination is
// centered. A window smaller than the base stays at 1x and may be clipped.
ScaleResult IntegerScale(int window_w, int window_h, int base_w, int base_h);

// mode 0 is IntegerScale. 1, 2, and 3 request that factor, clamped down so
// the frame still fits. The destination stays centered.
ScaleResult ScaleForMode(int window_w, int window_h, int base_w, int base_h, int mode);

} // namespace bd
