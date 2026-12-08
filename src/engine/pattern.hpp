#pragma once

#include "engine/framebuffer.hpp"
#include "engine/osk.hpp"

namespace bd {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

struct PatternLayout {
  Rect status;
  Rect caption;
  Rect tl;
  Rect tr;
  Rect bl;
  Rect br;
};

struct MenuView {
  bool open = false;
  int index = 0;
};

struct FrameView {
  double fps = 0;
  double frame_ms = 0;
  bool show_fps = true;
  int cursor_x = 0;
  int cursor_y = 0;
  bool box = false;
  int box_x0 = 0;
  int box_y0 = 0;
  int box_x1 = 0;
  int box_y1 = 0;
  bool add_select = false;
  bool queue = false;
  int cycle = 0;
  int group = 0;
  bool command1 = false;
  bool command2 = false;
  MenuView menu;
  const Osk* osk = nullptr;
};

inline constexpr int kMenuCount = 4;

PatternLayout LayoutFor(int width, int height);
void DrawFrame(Framebuffer& fb, const FrameView& view);
void DrawMenu(Framebuffer& fb, const MenuView& menu);
void DrawOsk(Framebuffer& fb, const Osk& osk);

} // namespace bd
