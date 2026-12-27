#include "engine/bindings.hpp"
#include "engine/cursor.hpp"
#include "engine/datadir.hpp"
#include "engine/font.hpp"
#include "engine/framebuffer.hpp"
#include "engine/osk.hpp"
#include "engine/pattern.hpp"
#include "engine/png.hpp"
#include "engine/scale.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int g_failed = 0;

void Check(bool cond, const char* text, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << ": " << text << '\n';
    ++g_failed;
  }
}

#define CHECK(cond) Check(static_cast<bool>(cond), #cond, __LINE__)

std::string ReadFile(const std::string& path) {
  std::ifstream in(path);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void ExpectScale(int drawable_w, int drawable_h, int base_w, int base_h, int want) {
  const bd::ScaleResult got = bd::IntegerScale(drawable_w, drawable_h, base_w, base_h);
  CHECK(got.scale == want);
  CHECK(got.w == base_w * want);
  CHECK(got.h == base_h * want);
  CHECK(got.x == (drawable_w - got.w) / 2);
  CHECK(got.y == (drawable_h - got.h) / 2);
  CHECK(got.x >= 0);
  CHECK(got.y >= 0);
  CHECK(got.x + got.w <= drawable_w);
  CHECK(got.y + got.h <= drawable_h);
}

void TestScale() {
  // Physical 1080p. 640x480 fits at 2x (1280x960). 800x600 fits at 1x.
  ExpectScale(1920, 1080, 640, 480, 2);
  ExpectScale(1920, 1080, 800, 600, 1);
  // The logical desktop KDE reports at 1.5x. Using it instead of the drawable
  // is what produced a 1x image on the 1080p panel.
  ExpectScale(1280, 720, 640, 480, 1);
  ExpectScale(2560, 1080, 800, 600, 1);
  ExpectScale(3840, 2160, 640, 480, 4);
  ExpectScale(2560, 1440, 640, 480, 3);
  ExpectScale(1280, 720, 800, 600, 1);

  const bd::ScaleResult exact = bd::IntegerScale(640, 480, 640, 480);
  CHECK(exact.scale == 1);
  CHECK(exact.x == 0);
  CHECK(exact.y == 0);

  const bd::ScaleResult tiny = bd::IntegerScale(320, 200, 640, 480);
  CHECK(tiny.scale == 1);

  const bd::ScaleResult fit = bd::ScaleForMode(1920, 1080, 640, 480, 0);
  CHECK(fit.scale == 2);
  const bd::ScaleResult one = bd::ScaleForMode(1920, 1080, 640, 480, 1);
  CHECK(one.scale == 1);
  CHECK(one.w == 640);
  CHECK(one.x == (1920 - 640) / 2);
  const bd::ScaleResult asked = bd::ScaleForMode(1920, 1080, 640, 480, 3);
  CHECK(asked.scale == 2);
  const bd::ScaleResult uhd = bd::ScaleForMode(3840, 2160, 640, 480, 4);
  CHECK(uhd.scale == 4);
  CHECK(uhd.w == 2560);
  CHECK(uhd.h == 1920);
  const bd::ScaleResult clamped = bd::ScaleForMode(3840, 2160, 640, 480, 9);
  CHECK(clamped.scale == 4);

  // 1.5x: window is 1280x720, drawable is 1920x1080. The mouse is in window
  // coordinates. The controller cursor is in logical pixels. Both go through
  // the same transform, so the center of the window is the center of the view.
  bd::ViewTransform hidpi;
  hidpi.window_w = 1280;
  hidpi.window_h = 720;
  hidpi.drawable_w = 1920;
  hidpi.drawable_h = 1080;
  hidpi.dest = bd::IntegerScale(1920, 1080, 640, 480);
  CHECK(hidpi.dest.scale == 2);
  const bd::LogicalPoint center = bd::WindowToLogical(640.f, 360.f, hidpi);
  CHECK(std::fabs(center.x - 320.f) < 1e-3f);
  CHECK(std::fabs(center.y - 240.f) < 1e-3f);
  const bd::LogicalPoint back = bd::LogicalToWindow(center.x, center.y, hidpi);
  CHECK(std::fabs(back.x - 640.f) < 1e-2f);
  CHECK(std::fabs(back.y - 360.f) < 1e-2f);
  const bd::LogicalPoint stick = bd::LogicalToWindow(100.f, 80.f, hidpi);
  const bd::LogicalPoint mouse = bd::WindowToLogical(stick.x, stick.y, hidpi);
  CHECK(std::fabs(mouse.x - 100.f) < 1e-2f);
  CHECK(std::fabs(mouse.y - 80.f) < 1e-2f);
  const bd::LogicalPoint bar = bd::WindowToLogical(0.f, 0.f, hidpi);
  CHECK(bar.x < 0.f);
  CHECK(bar.y < 0.f);

  bd::ViewTransform same;
  same.window_w = 1920;
  same.window_h = 1080;
  same.drawable_w = 1920;
  same.drawable_h = 1080;
  same.dest = bd::IntegerScale(1920, 1080, 640, 480);
  const bd::LogicalPoint pixel = bd::WindowToLogical(320.f + 20.f, 60.f + 40.f, same);
  CHECK(std::fabs(pixel.x - 10.f) < 1e-3f);
  CHECK(std::fabs(pixel.y - 20.f) < 1e-3f);
}

void TestCursor() {
  CHECK(bd::ApplyDeadzone(0.1f, 0.2f) == 0.f);
  CHECK(std::fabs(bd::ApplyDeadzone(1.f, 0.2f) - 1.f) < 1e-5f);
  CHECK(std::fabs(bd::ApplyDeadzone(0.6f, 0.2f) - 0.5f) < 1e-4f);
  CHECK(std::fabs(bd::ApplyDeadzone(-0.6f, 0.2f) + 0.5f) < 1e-4f);
  CHECK(bd::CursorFactor(0.f, 3.f, 4.f) == 1.f);
  CHECK(bd::CursorFactor(1.f, 3.f, 4.f) == 4.f);
  CHECK(std::fabs(bd::CursorFactor(0.5f, 3.f, 4.f) - 2.5f) < 1e-5f);

  bd::Cursor cursor;
  cursor.speed = 100.f;
  cursor.accel = 3.f;
  cursor.cap = 4.f;
  cursor.max_x = 1000.f;
  cursor.max_y = 1000.f;
  cursor.Integrate(1.f, 0.f, 1.f);
  CHECK(std::fabs(cursor.x - 100.f) < 1e-3f);
  CHECK(std::fabs(cursor.hold - 1.f) < 1e-5f);
  cursor.Integrate(1.f, 0.f, 1.f);
  CHECK(std::fabs(cursor.x - 500.f) < 1e-2f);
  cursor.Integrate(0.f, 0.f, 0.1f);
  CHECK(cursor.hold == 0.f);
}

void TestBindings() {
  const std::string file = ReadFile(BD_BINDINGS_PATH);
  CHECK(file == bd::DefaultBindingsText());
  std::vector<std::string> warnings;
  const bd::Bindings bindings = bd::ParseBindings(file, &warnings);
  CHECK(warnings.empty());
  CHECK(std::fabs(bindings.deadzone - 0.20f) < 1e-6f);
  CHECK(bindings.cursor_x == "leftx");
  CHECK(bindings.camera_y == "righty");
  CHECK(bd::CountSources(bindings, bd::Action::Confirm) == 3);
  CHECK(bd::HasSource(bindings, bd::Action::Confirm, bd::SourceKind::ControllerButton, "a"));
  CHECK(bd::HasSource(bindings, bd::Action::Confirm, bd::SourceKind::MouseButton, "left"));
  CHECK(bd::HasSource(bindings, bd::Action::Confirm, bd::SourceKind::Key, "return"));
  CHECK(bd::HasSource(bindings, bd::Action::AddSelect, bd::SourceKind::ControllerButton, "paddle1"));
  CHECK(bd::HasSource(bindings, bd::Action::Queue, bd::SourceKind::ControllerButton, "paddle2"));
  CHECK(bd::HasSource(bindings, bd::Action::Queue, bd::SourceKind::Key, "lctrl"));
  CHECK(bd::HasSource(bindings, bd::Action::GroupPrev, bd::SourceKind::ControllerAxis, "triggerleft"));
  CHECK(bd::HasSource(bindings, bd::Action::Menu, bd::SourceKind::ControllerButton, "start"));
  CHECK(!bd::ActionFromName("palette"));
}

void TestOsk() {
  bd::Osk osk;
  osk.Toggle();
  CHECK(osk.open);
  CHECK(osk.FocusLabel() == "A");
  CHECK(osk.Activate() == bd::OskResult::Append);
  CHECK(osk.text == "A");
  CHECK(osk.Space() == bd::OskResult::Append);
  CHECK(osk.text == "A ");
  osk.row = 4;
  osk.col = 0;
  CHECK(osk.FocusLabel() == "BKSP");
  osk.Move(1, 0);
  CHECK(osk.FocusLabel() == "CLEAR");
  CHECK(osk.Activate() == bd::OskResult::Backspace);
  CHECK(osk.text.empty());
  osk.Move(1, 0);
  CHECK(osk.FocusLabel() == "DONE");
  CHECK(osk.Activate() == bd::OskResult::Close);
  CHECK(!osk.open);
  osk.Open();
  osk.text = "AB";
  CHECK(osk.Backspace() == bd::OskResult::Backspace);
  CHECK(osk.text == "A");
  osk.text.clear();
  CHECK(osk.Backspace() == bd::OskResult::Close);
  CHECK(!osk.open);
  osk.Open();
  osk.text = "NAME";
  CHECK(osk.Confirm() == bd::OskResult::Close);
  CHECK(!osk.open);
  CHECK(osk.text == "NAME");
  CHECK(bd::Osk::kLegend == "A:TYPE  B:DEL  X:SPACE  Y/START:DONE");
  CHECK(bd::TextWidth(bd::Osk::kLegend, 1) < 640);

  bd::Framebuffer fb(640, 480);
  osk.Open();
  osk.text = "ACE";
  bd::DrawOsk(fb, osk);
  bool legend_ink = false;
  for (int y = 480 - 32 - 16; y < 480 - 32 && !legend_ink; ++y) {
    for (int x = 0; x < 640; ++x) {
      const bd::Color px = fb.At(x, y);
      if (px.r == 232 && px.g == 224 && px.b == 208) {
        legend_ink = true;
        break;
      }
    }
  }
  CHECK(legend_ink);
}

void TestPattern() {
  bd::Framebuffer fb(640, 480);
  bd::FrameView view;
  view.cursor_x = 320;
  view.cursor_y = 240;
  bd::DrawFrame(fb, view);

  const bd::PatternLayout layout = bd::LayoutFor(640, 480);
  CHECK(layout.tl.x == 8);
  CHECK(layout.tl.y == 40);
  CHECK(layout.tl.w == 308);
  CHECK(layout.tl.h == 196);
  CHECK(layout.tr.x == 324);
  CHECK(layout.bl.y == 244);
  CHECK(layout.br.x == 324);
  CHECK(layout.br.y == 244);

  const bd::Color red = fb.At(24, 48);
  const bd::Color green = fb.At(340, 48);
  const bd::Color blue = fb.At(24, 260);
  const bd::Color yellow = fb.At(340, 260);
  CHECK(red == (bd::Color{192, 57, 43, 255}));
  CHECK(green == (bd::Color{30, 132, 73, 255}));
  CHECK(blue == (bd::Color{36, 113, 163, 255}));
  CHECK(yellow == (bd::Color{212, 172, 13, 255}));
  CHECK(fb.At(0, 0) == (bd::Color{20, 24, 28, 255}));
  CHECK(fb.At(0, 479) == (bd::Color{20, 24, 28, 255}));

  bd::Framebuffer wide(800, 600);
  bd::DrawFrame(wide, view);
  const bd::PatternLayout wide_layout = bd::LayoutFor(800, 600);
  CHECK(wide.At(wide_layout.tl.x + 4, wide_layout.tl.y + 4) == red);
}

void TestPng() {
  const uint8_t pixel[4] = {255, 0, 0, 255};
  const auto path = std::filesystem::temp_directory_path() / "beatdown-engine-pixel.png";
  CHECK(bd::WritePng(path.string(), 1, 1, pixel));
  const std::string bytes = ReadFile(path.string());
  CHECK(bytes.size() > 24);
  CHECK(static_cast<unsigned char>(bytes[0]) == 137);
  CHECK(bytes[1] == 'P');
  CHECK(bytes[2] == 'N');
  CHECK(bytes[3] == 'G');
  CHECK(bytes.substr(12, 4) == "IHDR");
  CHECK(static_cast<unsigned char>(bytes[16]) == 0);
  CHECK(static_cast<unsigned char>(bytes[19]) == 1);
  CHECK(static_cast<unsigned char>(bytes[23]) == 1);
  std::filesystem::remove(path);
}

void TestDataDir() {
  const std::string fixture = BD_FIXTURE_DIR;
  const bd::DataDirList listed = bd::ListDataDir(fixture);
  CHECK(listed.error.empty());
  CHECK(listed.files.size() == 1);
  CHECK(listed.files[0] == "note.txt");

  const bd::DataDirList missing = bd::ListDataDir(fixture + "-missing");
  CHECK(!missing.error.empty());
  CHECK(missing.files.empty());

  const auto root = std::filesystem::temp_directory_path() / "beatdown-engine-list";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root / "sub");
  {
    std::ofstream out(root / "sub" / "hello.txt");
    out << "synthetic\n";
  }
  const bd::DataDirList nested = bd::ListDataDir(root.string());
  CHECK(nested.error.empty());
  CHECK(nested.files.size() == 1);
  CHECK(nested.files[0] == "sub/hello.txt");
  std::filesystem::remove_all(root);
}

} // namespace

int TestFormats();
int TestUnits();
int TestPlay();
int TestFight();
int TestMission();
int TestMedia();
int TestSkirmish();

void Phase(const char* name) {
  if (std::getenv("BEATDOWN_TEST_TRACE") == nullptr) {
    return;
  }
  std::cerr << "phase " << name << '\n';
  std::cerr.flush();
}

int main() {
  Phase("scale");
  TestScale();
  Phase("cursor");
  TestCursor();
  Phase("bindings");
  TestBindings();
  Phase("osk");
  TestOsk();
  Phase("pattern");
  TestPattern();
  Phase("png");
  TestPng();
  Phase("datadir");
  TestDataDir();
  Phase("formats");
  g_failed += TestFormats();
  Phase("units");
  g_failed += TestUnits();
  Phase("play");
  g_failed += TestPlay();
  Phase("fight");
  g_failed += TestFight();
  Phase("mission");
  g_failed += TestMission();
  Phase("media");
  g_failed += TestMedia();
  Phase("skirmish");
  g_failed += TestSkirmish();
  if (g_failed != 0) {
    std::cerr << g_failed << " check(s) failed\n";
    return 1;
  }
  std::cout << "ok\n";
  return 0;
}
