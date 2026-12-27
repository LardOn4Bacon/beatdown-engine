#include "engine/pattern.hpp"

#include "engine/font.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace bd {
namespace {

constexpr int kStatusH = 32;
constexpr int kCaptionH = 32;
constexpr int kMargin = 8;
constexpr int kGap = 8;

constexpr Color kBg{26, 26, 26, 255};
constexpr Color kBar{20, 24, 28, 255};
constexpr Color kRed{192, 57, 43, 255};
constexpr Color kGreen{30, 132, 73, 255};
constexpr Color kBlue{36, 113, 163, 255};
constexpr Color kYellow{212, 172, 13, 255};
constexpr Color kInk{232, 224, 208, 255};
constexpr Color kFocus{244, 208, 63, 255};
constexpr Color kPanel{18, 22, 28, 255};
constexpr Color kCell{44, 62, 80, 255};

void DrawCrosshair(Framebuffer& fb, int x, int y) {
  const Color black{0, 0, 0, 255};
  fb.FillRect(x - 5, y - 1, 11, 3, black);
  fb.FillRect(x - 1, y - 5, 3, 11, black);
  fb.FillRect(x - 4, y, 9, 1, kInk);
  fb.FillRect(x, y - 4, 1, 9, kInk);
}

void DrawOskInternal(Framebuffer& fb, const Osk& osk) {
  const int panel_top = fb.height() / 2;
  const int panel_bottom = fb.height() - kCaptionH;
  fb.FillRect(0, panel_top, fb.width(), panel_bottom - panel_top, kPanel);
  const std::string field = osk.text.empty() ? std::string("_") : osk.text;
  DrawText(fb, 8, panel_top + 6, field, kInk, 2);

  constexpr int cols = Osk::kCols;
  constexpr int rows = Osk::kRows;
  constexpr int kLegendH = 16;
  const int grid_top = panel_top + 28;
  const int grid_h = panel_bottom - grid_top - kLegendH - 4;
  const int cell_w = (fb.width() - 16) / cols;
  const int cell_h = grid_h / rows;
  if (cell_w < 4 || cell_h < 4) {
    return;
  }
  for (int row = 0; row < rows; ++row) {
    for (int col = 0; col < cols; ++col) {
      const std::string_view label = osk.CellAt(row, col);
      if (label.empty()) {
        continue;
      }
      const int x = 8 + col * cell_w;
      const int y = grid_top + row * cell_h;
      const bool focus = row == osk.row && col == osk.col;
      fb.FillRect(x + 1, y + 1, cell_w - 2, cell_h - 2, focus ? kFocus : kCell);
      const int scale = cell_h >= 24 ? 2 : 1;
      const int tw = TextWidth(label, scale);
      const int tx = x + (cell_w - tw) / 2;
      const int ty = y + (cell_h - 7 * scale) / 2;
      DrawText(fb, tx, ty, label, focus ? Color{20, 16, 8, 255} : kInk, scale);
    }
  }
  const int legend_w = TextWidth(Osk::kLegend, 1);
  const int legend_x = legend_w < fb.width() ? (fb.width() - legend_w) / 2 : 8;
  DrawText(fb, legend_x, panel_bottom - kLegendH + 2, Osk::kLegend, kInk, 1);
}

void DrawMenuInternal(Framebuffer& fb, const MenuView& menu) {
  constexpr int kMenuW = 220;
  constexpr int kMenuTop = 36;
  constexpr int kMenuItemH = 22;
  constexpr int kMenuBottom = 10;
  constexpr int ph = kMenuTop + kMenuCount * kMenuItemH + kMenuBottom;
  const int x = (fb.width() - kMenuW) / 2;
  const int y = (fb.height() - ph) / 2;
  fb.FillRect(x, y, kMenuW, ph, kPanel);
  fb.StrokeRect(x, y, kMenuW, ph, kFocus, 2);
  DrawText(fb, x + 16, y + 10, "MENU", kInk, 2);
  const char* items[] = {"RESUME", "MAPS", "VIEWER", "KEYBOARD"};
  for (int i = 0; i < kMenuCount; ++i) {
    const int iy = y + kMenuTop + i * kMenuItemH;
    if (i == menu.index) {
      fb.FillRect(x + 10, iy - 2, kMenuW - 20, 18, kFocus);
      DrawText(fb, x + 16, iy, items[i], Color{20, 16, 8, 255}, 2);
    } else {
      DrawText(fb, x + 16, iy, items[i], kInk, 2);
    }
  }
}

} // namespace

PatternLayout LayoutFor(int width, int height) {
  PatternLayout layout;
  layout.status = {0, 0, width, kStatusH};
  layout.caption = {0, height - kCaptionH, width, kCaptionH};
  const int x0 = kMargin;
  const int y0 = kStatusH + kMargin;
  const int x1 = width - kMargin;
  const int y1 = height - kCaptionH - kMargin;
  const int mid_x = (x0 + x1) / 2;
  const int mid_y = (y0 + y1) / 2;
  const int half_gap = kGap / 2;
  layout.tl = {x0, y0, mid_x - half_gap - x0, mid_y - half_gap - y0};
  layout.tr = {mid_x + half_gap, y0, x1 - (mid_x + half_gap), mid_y - half_gap - y0};
  layout.bl = {x0, mid_y + half_gap, mid_x - half_gap - x0, y1 - (mid_y + half_gap)};
  layout.br = {mid_x + half_gap, mid_y + half_gap, x1 - (mid_x + half_gap), y1 - (mid_y + half_gap)};
  return layout;
}

void DrawFrame(Framebuffer& fb, const FrameView& view) {
  const PatternLayout layout = LayoutFor(fb.width(), fb.height());
  fb.Clear(kBg);
  fb.FillRect(layout.status.x, layout.status.y, layout.status.w, layout.status.h, kBar);
  fb.FillRect(layout.caption.x, layout.caption.y, layout.caption.w, layout.caption.h, kBar);
  fb.FillRect(layout.tl.x, layout.tl.y, layout.tl.w, layout.tl.h, kRed);
  fb.FillRect(layout.tr.x, layout.tr.y, layout.tr.w, layout.tr.h, kGreen);
  fb.FillRect(layout.bl.x, layout.bl.y, layout.bl.w, layout.bl.h, kBlue);
  fb.FillRect(layout.br.x, layout.br.y, layout.br.w, layout.br.h, kYellow);

  char status[96];
  if (view.show_fps) {
    std::snprintf(status, sizeof status, "FPS %.1f  %.1fMS  C%d G%d", view.fps, view.frame_ms, view.cycle, view.group);
  } else {
    std::snprintf(status, sizeof status, "C%d G%d", view.cycle, view.group);
  }
  std::string line(status);
  if (view.add_select) {
    line += " ADD";
  }
  if (view.queue) {
    line += " QUE";
  }
  if (view.command1) {
    line += " CMD1";
  }
  if (view.command2) {
    line += " CMD2";
  }
  DrawText(fb, 8, 8, line, kInk, 2);

  constexpr std::string_view kTitle = "BEATDOWN";
  const int title_w = TextWidth(kTitle, 2);
  const int title_x = (fb.width() - title_w) / 2;
  const int title_y = layout.caption.y + (kCaptionH - 14) / 2;
  DrawText(fb, title_x, title_y, kTitle, kInk, 2);

  if (view.box) {
    const int x = view.box_x0 < view.box_x1 ? view.box_x0 : view.box_x1;
    const int y = view.box_y0 < view.box_y1 ? view.box_y0 : view.box_y1;
    const int w = std::abs(view.box_x1 - view.box_x0);
    const int h = std::abs(view.box_y1 - view.box_y0);
    fb.StrokeRect(x, y, w, h, kFocus, 1);
  }

  if (view.osk && view.osk->open) {
    DrawOskInternal(fb, *view.osk);
  } else if (view.menu.open) {
    DrawMenuInternal(fb, view.menu);
  }

  DrawCrosshair(fb, view.cursor_x, view.cursor_y);
}

void DrawMenu(Framebuffer& fb, const MenuView& menu) { DrawMenuInternal(fb, menu); }

void DrawOsk(Framebuffer& fb, const Osk& osk) { DrawOskInternal(fb, osk); }

} // namespace bd
