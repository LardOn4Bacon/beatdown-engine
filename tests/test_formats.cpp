#include "engine/container.hpp"
#include "engine/datadir.hpp"
#include "engine/palette.hpp"
#include "engine/pattern.hpp"
#include "engine/png.hpp"
#include "engine/rle.hpp"
#include "engine/sprites.hpp"
#include "engine/viewer.hpp"
#include "synthetic.hpp"

#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

void Check(bool cond, const char* text, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << ": " << text << '\n';
    ++g_failed;
  }
}

#define CHECK(cond) Check(static_cast<bool>(cond), #cond, __LINE__)

void TestPalette() {
  const std::vector<uint8_t> indices = {1, 2, 1, 2};
  const auto bmp = synthetic::MakeBmp(2, 2, synthetic::GamePalette(), indices);
  const auto palette = bd::ParseBmpPalette(bmp.data(), bmp.size());
  CHECK(palette);
  CHECK(palette.value.colors.size() == 256);
  CHECK(palette.value.colors[0] == (bd::Color{0, 0, 0, 255}));
  CHECK(palette.value.colors[1] == (bd::Color{220, 20, 20, 255}));
  CHECK(palette.value.colors[2] == (bd::Color{20, 180, 40, 255}));
  CHECK(palette.value.colors[255] == (bd::Color{255, 255, 255, 255}));

  const auto image = bd::ParseBmpImage(bmp.data(), bmp.size());
  CHECK(image);
  CHECK(image.value.width == 2);
  CHECK(image.value.height == 2);
  CHECK(image.value.indices.size() == 4);
  CHECK(image.value.indices[0] == 1);
  CHECK(image.value.indices[1] == 2);
  CHECK(image.value.indices[2] == 1);
  CHECK(image.value.indices[3] == 2);

  std::vector<synthetic::Rgb> four = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}, {10, 11, 12}};
  auto small = synthetic::MakeBmp(1, 1, four, {2});
  small[54 + 3] = 0xff;
  const auto partial = bd::ParseBmpPalette(small.data(), small.size());
  CHECK(partial);
  CHECK(partial.value.colors.size() == 4);
  CHECK(partial.value.colors[2] == (bd::Color{7, 8, 9, 255}));

  auto bad = bmp;
  bad[0] = 'X';
  CHECK(!bd::ParseBmpPalette(bad.data(), bad.size()));
  bad = bmp;
  bad[28] = 24;
  CHECK(!bd::ParseBmpPalette(bad.data(), bad.size()));
  CHECK(!bd::ParseBmpPalette(bmp.data(), 60));
  bad = bmp;
  bad[46] = 1;
  bad[47] = 1;
  CHECK(!bd::ParseBmpPalette(bad.data(), bad.size()));
  bad = bmp;
  bad[22] = 0;
  bad[23] = 0;
  bad[24] = 0;
  bad[25] = 0;
  CHECK(!bd::ParseBmpImage(bad.data(), bad.size()));
  bad = bmp;
  bad[30] = 1;
  CHECK(!bd::ParseBmpImage(bad.data(), bad.size()));
}

void TestContainer() {
  const std::vector<uint8_t> a = {'A', 'A', 'A', 'A'};
  const std::vector<uint8_t> b = {'B', 'B'};
  const auto file = synthetic::MakeContainer({a, b});
  const auto parsed = bd::ParseContainer(file.data(), file.size());
  CHECK(parsed);
  CHECK(parsed.value.count == 2);
  const auto first = bd::ContainerEntryBytes(parsed.value, file.data(), file.size(), 0);
  const auto second = bd::ContainerEntryBytes(parsed.value, file.data(), file.size(), 1);
  CHECK(first);
  CHECK(second);
  CHECK(first.value.size == 4);
  CHECK(std::memcmp(first.value.data, a.data(), 4) == 0);
  CHECK(second.value.size == 2);
  CHECK(second.value.data[0] == 'B');
  CHECK(!bd::ContainerEntryBytes(parsed.value, file.data(), file.size(), 2));

  auto bad = file;
  bad[0] = 1;
  CHECK(!bd::ParseContainer(bad.data(), bad.size()));
  bad = file;
  bad[4] = 200;
  CHECK(!bd::ParseContainer(bad.data(), bad.size()));
  bad = file;
  bad[8 + 4 * 50] = 1;
  CHECK(!bd::ParseContainer(bad.data(), bad.size()));
  bad = file;
  bad.push_back(0);
  CHECK(!bd::ParseContainer(bad.data(), bad.size()));

  std::vector<uint8_t> outside(0x408, 0);
  outside[0] = 0x08;
  outside[1] = 0x04;
  outside[4] = 1;
  outside[8] = 32;
  outside[0x208] = 0xf0;
  outside[0x209] = 0xff;
  outside[0x20a] = 0xff;
  outside[0x20b] = 0xff;
  CHECK(!bd::ParseContainer(outside.data(), outside.size()));

  const auto empty = synthetic::MakeContainer({});
  const auto empty_parsed = bd::ParseContainer(empty.data(), empty.size());
  CHECK(empty_parsed);
  CHECK(empty_parsed.value.count == 0);
}

void TestRle() {
  const std::vector<int16_t> pixels = {0x11, 0x22, -1, 0x33};
  const auto encoded = synthetic::EncodeRecord(2, 2, pixels);
  const uint8_t hand[] = {0x0c, 0x00, 0x00, 0x00, 0x04, 0x00, 0x02, 0x11, 0x22, 0x00, 0x81, 0x01, 0x33, 0x00};
  CHECK(encoded.size() == sizeof hand);
  CHECK(std::memcmp(encoded.data(), hand, sizeof hand) == 0);

  auto records = bd::SplitFrameRecords(encoded.data(), encoded.size());
  CHECK(records);
  CHECK(records.value.size() == 1);
  CHECK(!records.value[0].empty);
  auto frame = bd::DecodeRleFrame(records.value[0].body.data(), records.value[0].body.size());
  CHECK(frame);
  CHECK(frame.value.width == 2);
  CHECK(frame.value.height == 2);
  CHECK(frame.value.pixels.size() == 4);
  CHECK(frame.value.pixels[0] == 0x11);
  CHECK(frame.value.pixels[1] == 0x22);
  CHECK(frame.value.pixels[2] == -1);
  CHECK(frame.value.pixels[3] == 0x33);

  const uint8_t shared[] = {0x00, 0x00, 0x00, 0x00, 0x84, 0x00};
  auto shared_frame = bd::DecodeRleFrame(shared, sizeof shared);
  CHECK(shared_frame);
  CHECK(shared_frame.value.width == 4);
  CHECK(shared_frame.value.height == 2);
  CHECK(shared_frame.value.pixels.size() == 8);
  for (int16_t pixel : shared_frame.value.pixels) {
    CHECK(pixel == -1);
  }

  const uint8_t undefined[] = {0x00, 0x00, 0x00, 0x00, 0x80, 0x00};
  CHECK(!bd::DecodeRleFrame(undefined, sizeof undefined));

  const uint8_t truncated[] = {0x00, 0x00, 0x00, 0x00, 0x03, 0x01, 0x02};
  CHECK(!bd::DecodeRleFrame(truncated, sizeof truncated));

  const uint8_t ragged[] = {0x00, 0x00, 0x03, 0x00, 0x01, 0x11, 0x00, 0x02, 0x22, 0x33, 0x00};
  CHECK(!bd::DecodeRleFrame(ragged, sizeof ragged, 2));

  std::vector<int16_t> wide(128 * 2, 7);
  const auto wide_rec = synthetic::EncodeRecord(128, 2, wide);
  auto wide_records = bd::SplitFrameRecords(wide_rec.data(), wide_rec.size());
  CHECK(wide_records);
  auto wide_frame = bd::DecodeRleFrame(wide_records.value[0].body.data(), wide_records.value[0].body.size());
  CHECK(wide_frame);
  CHECK(wide_frame.value.width == 128);
  CHECK(wide_frame.value.height == 2);
  CHECK(wide_frame.value.pixels.back() == 7);

  const uint8_t overrun[] = {0x0a, 0x00, 0x01, 0x02};
  CHECK(!bd::SplitFrameRecords(overrun, sizeof overrun));
  const uint8_t trailing[] = {0x00, 0x00, 0xff};
  CHECK(!bd::SplitFrameRecords(trailing, sizeof trailing));
  const uint8_t empty_slot[] = {0x00, 0x00};
  auto empty = bd::SplitFrameRecords(empty_slot, sizeof empty_slot);
  CHECK(empty);
  CHECK(empty.value.size() == 1);
  CHECK(empty.value[0].empty);
}

void TestCspAndBank() {
  const auto csp_bytes = synthetic::SampleCsp();
  const auto csp = bd::ParseCsp(csp_bytes.data(), csp_bytes.size());
  CHECK(csp);
  CHECK(csp.value.records_per_group == 2);
  CHECK(csp.value.frames.size() == 4);
  CHECK(!csp.value.frames[0].empty);
  CHECK(csp.value.frames[0].width == 4);
  CHECK(csp.value.frames[0].height == 2);
  CHECK(csp.value.frames[0].pixels == synthetic::SampleFrame0());
  CHECK(csp.value.frames[1].pixels == synthetic::SampleFrame1());
  CHECK(csp.value.frames[2].empty);
  CHECK(csp.value.frames[3].pixels == synthetic::SampleFrame3());

  const uint8_t zero_group[] = {0x00, 0x00};
  CHECK(!bd::ParseCsp(zero_group, sizeof zero_group));
  CHECK(!bd::ParseCsp(csp_bytes.data(), 1));

  auto mismatched = synthetic::EncodeRecord(2, 2, {1, 2, 3, 4});
  auto other = synthetic::EncodeRecord(3, 2, {1, 2, 3, 4, 5, 6});
  std::vector<uint8_t> bad_csp;
  synthetic::WriteU16(bad_csp, 2);
  bad_csp.insert(bad_csp.end(), mismatched.begin(), mismatched.end());
  bad_csp.insert(bad_csp.end(), other.begin(), other.end());
  CHECK(!bd::ParseCsp(bad_csp.data(), bad_csp.size()));

  CHECK(bd::BankRecordIndex(1, 2, 3, 1) == 167);
  std::vector<uint8_t> bank;
  const auto painted = synthetic::EncodeRecord(2, 2, {0x11, 0x22, -1, 0x33});
  for (int i = 0; i < 768; ++i) {
    const auto rec = i == 167 ? painted : synthetic::EmptyRecord();
    bank.insert(bank.end(), rec.begin(), rec.end());
  }
  auto records = bd::ParseBank(bank.data(), bank.size());
  CHECK(records);
  CHECK(records.value.size() == 768);
  auto decoded = bd::DecodeBankRecord(records.value[167]);
  CHECK(decoded);
  CHECK(decoded.value.pixels.size() == 4);
  CHECK(decoded.value.pixels[0] == 0x11);
  CHECK(decoded.value.pixels[2] == -1);
  auto empty = bd::DecodeBankRecord(records.value[166]);
  CHECK(empty);
  CHECK(empty.value.empty);

  const auto short_bank = synthetic::MakeContainer({synthetic::EmptyRecord()});
  CHECK(!bd::ParseBankContainer(short_bank.data(), short_bank.size()));

  const auto container = synthetic::SampleBankContainer();
  auto banks = bd::ParseBankContainer(container.data(), container.size());
  CHECK(banks);
  CHECK(banks.value.banks.size() == 1);
  CHECK(banks.value.banks[0].size() == 768);
}

void TestDataRoot() {
  const auto root = std::filesystem::temp_directory_path() / "beatdown-engine-payload";
  std::filesystem::remove_all(root);
  const auto payload = root / "Program_Executable_Files";
  const std::string wrote = synthetic::WriteSampleTree(payload);
  CHECK(wrote.empty());

  const bd::DataRoot nested = bd::ResolveDataRoot(root.string());
  CHECK(nested.error.empty());
  CHECK(std::filesystem::equivalent(nested.path, payload));

  const bd::DataRoot direct = bd::ResolveDataRoot(payload.string());
  CHECK(direct.error.empty());
  CHECK(std::filesystem::equivalent(direct.path, payload));

  const bd::ResolvedPath sprite = bd::ResolveDataFile(payload.string(), "RES/SAMPLE.CSP");
  CHECK(sprite.error.empty());
  CHECK(std::filesystem::equivalent(sprite.path, payload / "res" / "Sample.CSP"));
  const bd::ResolvedPath escaped = bd::ResolveDataFile(payload.string(), "res/../secret.csp");
  CHECK(!escaped.error.empty());

  const bd::DataDirList listed = bd::ListSpriteFiles(payload.string());
  CHECK(listed.error.empty());
  CHECK(listed.files.size() == 3);
  CHECK(listed.files[0] == "BEATDOWN.DAT");

  const auto topped = std::filesystem::temp_directory_path() / "beatdown-engine-top";
  std::filesystem::remove_all(topped);
  CHECK(synthetic::WriteSampleTree(topped).empty());
  std::filesystem::create_directory(topped / "Program_Executable_Files");
  const bd::DataRoot stay = bd::ResolveDataRoot(topped.string());
  CHECK(stay.error.empty());
  CHECK(std::filesystem::equivalent(stay.path, topped));

  const bd::DataRoot missing = bd::ResolveDataRoot((root.string() + "-missing"));
  CHECK(!missing.error.empty());
  std::filesystem::remove_all(root);
  std::filesystem::remove_all(topped);
}

void TestViewer() {
  const auto root = std::filesystem::temp_directory_path() / "beatdown-engine-viewer";
  std::filesystem::remove_all(root);
  CHECK(synthetic::WriteSampleTree(root / "Program_Executable_Files").empty());

  bd::Viewer viewer;
  const std::string data_error = viewer.SetData(root.string());
  CHECK(data_error.empty());
  const std::string select_error = viewer.Select("res/sample.csp", 0, true, true);
  CHECK(select_error.empty());
  CHECK(viewer.file_name().find("Sample.CSP") != std::string::npos);
  CHECK(viewer.sprite_index() == 0);
  CHECK(viewer.frame_index() == 0);
  CHECK(viewer.palette() != nullptr);
  CHECK(viewer.palette()->colors.size() == 256);
  CHECK(viewer.palette()->colors[1] == (bd::Color{220, 20, 20, 255}));

  auto current = viewer.CurrentFrame();
  CHECK(current);
  CHECK(current.value.pixels == synthetic::SampleFrame0());

  bd::Framebuffer fb(640, 480);
  viewer.Draw(fb);
  const bd::SpritePlacement place = viewer.Placement(640, 480);
  CHECK(place.visible);
  CHECK(place.scale >= 2);
  CHECK(place.width == 4);
  CHECK(place.height == 2);
  const bd::Color red = fb.At(place.x + place.scale / 2, place.y + place.scale / 2);
  CHECK(red == (bd::Color{220, 20, 20, 255}));
  const bd::Color green = fb.At(place.x + 2 * place.scale + place.scale / 2, place.y + place.scale / 2);
  CHECK(green == (bd::Color{20, 180, 40, 255}));
  const bd::Color clear =
      fb.At(place.x + 3 * place.scale + place.scale / 2, place.y + place.scale + place.scale / 2);
  CHECK(clear == (bd::Color{32, 32, 36, 255}) || clear == (bd::Color{54, 54, 60, 255}));

  bd::ViewerInput step;
  step.frame_dir = 1;
  viewer.Handle(step);
  CHECK(viewer.frame_index() == 1);
  viewer.Draw(fb);
  const bd::SpritePlacement next = viewer.Placement(640, 480);
  const bd::Color moved = fb.At(next.x + next.scale / 2, next.y + next.scale / 2);
  CHECK(moved == (bd::Color{20, 180, 40, 255}));

  step = {};
  step.palette_dir = -1;
  viewer.Handle(step);
  CHECK(viewer.palette()->colors[1] == (bd::Color{10, 10, 220, 255}));
  viewer.Draw(fb);
  const bd::Color shifted = fb.At(next.x + next.scale / 2, next.y + next.scale / 2);
  CHECK(shifted == (bd::Color{180, 180, 20, 255}));
  const bd::Color blue = fb.At(next.x + next.scale / 2, next.y + next.scale + next.scale / 2);
  CHECK(blue == (bd::Color{10, 10, 220, 255}));

  const std::string at3 = viewer.Select("res/sample.csp", 3, true, true);
  CHECK(at3.empty());
  CHECK(viewer.sprite_index() == 1);
  CHECK(viewer.frame_index() == 1);
  auto third = viewer.CurrentFrame();
  CHECK(third);
  CHECK(third.value.pixels == synthetic::SampleFrame3());

  const std::string empty_frame = viewer.Select("res/sample.csp", 2, true, true);
  CHECK(empty_frame.empty());
  auto blank = viewer.CurrentFrame();
  CHECK(blank);
  CHECK(blank.value.empty);

  CHECK(!viewer.Select("res/sample.csp", 9, true, true).empty());

  viewer.Select("res/Sample.23", 0, true, true);
  CHECK(viewer.sprite_count() == 96);
  CHECK(viewer.frame_count() == 8);
  step = {};
  step.sprite_dir = 1;
  step.fast = true;
  viewer.Handle(step);
  CHECK(viewer.sprite_index() == 10);
  step = {};
  step.frame_dir = 1;
  step.fast = true;
  viewer.Handle(step);
  CHECK(viewer.frame_index() == 2);

  step = {};
  step.toggle_play = true;
  viewer.Handle(step);
  CHECK(viewer.playing());
  step = {};
  step.dt = 0.3f;
  viewer.Handle(step);
  CHECK(viewer.frame_index() == 4);

  bd::Viewer sheet_viewer;
  CHECK(sheet_viewer.SetData(root.string()).empty());
  CHECK(sheet_viewer.Select("res/sample.csp", 0, true, true).empty());
  const auto sheet = sheet_viewer.RenderSheet(4);
  CHECK(sheet);
  CHECK(sheet.value.width == 9);
  CHECK(sheet.value.height == 5);
  CHECK(sheet.value.pixels[0] == 220);
  CHECK(sheet.value.pixels[1] == 20);
  CHECK(sheet.value.pixels[2] == 20);
  const size_t clear_at = (static_cast<size_t>(1 * 9 + 3)) * 4;
  CHECK(sheet.value.pixels[clear_at] == 255);
  CHECK(sheet.value.pixels[clear_at + 1] == 0);
  CHECK(sheet.value.pixels[clear_at + 2] == 255);
  const size_t frame1 = static_cast<size_t>(5) * 4;
  CHECK(sheet.value.pixels[frame1] == 20);
  CHECK(sheet.value.pixels[frame1 + 1] == 180);

  const auto png_path = std::filesystem::temp_directory_path() / "beatdown-engine-sheet.png";
  CHECK(bd::WritePng(png_path.string(), sheet.value.width, sheet.value.height, sheet.value.pixels.data()));
  std::filesystem::remove(png_path);

  const auto only = std::filesystem::temp_directory_path() / "beatdown-engine-gray";
  std::filesystem::remove_all(only);
  std::filesystem::create_directories(only / "res");
  CHECK(synthetic::WriteBytes(only / "res" / "only.csp", synthetic::SampleCsp()).empty());
  bd::Viewer gray;
  CHECK(gray.SetData(only.string()).empty());
  CHECK(gray.Select("res/only.csp", 0, true, true).empty());
  CHECK(gray.palette()->colors[1] == (bd::Color{1, 1, 1, 255}));
  std::filesystem::remove_all(only);
  std::filesystem::remove_all(root);
}

void TestMenu() {
  bd::Framebuffer fb(640, 480);
  bd::FrameView view;
  view.menu.open = true;
  view.menu.index = 2;
  bd::DrawFrame(fb, view);
  CHECK(fb.At(320, 270) == (bd::Color{244, 208, 63, 255}));
}

} // namespace

int TestFormats() {
  TestPalette();
  TestContainer();
  TestRle();
  TestCspAndBank();
  TestDataRoot();
  TestViewer();
  TestMenu();
  return g_failed;
}
