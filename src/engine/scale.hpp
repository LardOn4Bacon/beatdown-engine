#pragma once

namespace bd {

struct ScaleResult {
  int scale = 1;
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

// Integer scale of a base resolution onto a drawable. The destination is
// centered. A drawable smaller than the base stays at 1x and may be clipped.
// Pass the physical pixel size (SDL drawable / renderer output), not the
// logical desktop size a fractional-scale compositor reports.
ScaleResult IntegerScale(int drawable_w, int drawable_h, int base_w, int base_h);

// mode 0 is IntegerScale. A positive mode requests that factor, clamped down
// so the frame still fits. The destination stays centered.
ScaleResult ScaleForMode(int drawable_w, int drawable_h, int base_w, int base_h, int mode);

// A point in the same space as an SDL mouse event (window coordinates).
struct LogicalPoint {
  float x = 0.f;
  float y = 0.f;
};

// Window size is SDL_GetWindowSize. Drawable size is the physical backbuffer
// the dest rect is measured in. On a fractional-scale desktop those differ:
// a 1920x1080 panel at 1.5x is a 1280x720 window with a 1920x1080 drawable.
struct ViewTransform {
  int window_w = 0;
  int window_h = 0;
  int drawable_w = 0;
  int drawable_h = 0;
  ScaleResult dest{};
};

// Mouse events are in window coordinates. The controller cursor is stored in
// logical view pixels. Both use this mapping, so a click and the stick land
// on the same pixel of the 640x480 (or 800x600) view.
LogicalPoint WindowToLogical(float window_x, float window_y, const ViewTransform& view);
LogicalPoint LogicalToWindow(float logical_x, float logical_y, const ViewTransform& view);

} // namespace bd
