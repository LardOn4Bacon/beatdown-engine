#include "engine/container.hpp"
#include "engine/cti.hpp"
#include "engine/datadir.hpp"
#include "engine/mapfile.hpp"
#include "engine/mapview.hpp"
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

  const uint8_t skip0[] = {0x00, 0x00, 0x00, 0x00, 0x80, 0x00};
  auto skip_frame = bd::DecodeRleFrame(skip0, sizeof skip0);
  CHECK(skip_frame);
  CHECK(skip_frame.value.width == 0);
  CHECK(skip_frame.value.height == 2);
  CHECK(skip_frame.value.pixels.empty());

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
  const auto zero = bd::ParseCsp(zero_group, sizeof zero_group);
  CHECK(zero);
  CHECK(zero.value.records_per_group == 1);
  CHECK(zero.value.frames.empty());
  const uint8_t zero_record[] = {0x00, 0x00, 0x00, 0x00};
  const auto zero_one = bd::ParseCsp(zero_record, sizeof zero_record);
  CHECK(zero_one);
  CHECK(zero_one.value.records_per_group == 1);
  CHECK(zero_one.value.frames.size() == 1);
  CHECK(zero_one.value.frames[0].empty);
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
  CHECK(!gray.Select("res/only.csp", 0, true, true).empty());
  CHECK(gray.palette() == nullptr);
  std::filesystem::remove_all(only);
  std::filesystem::remove_all(root);
}

void TestMenu() {
  bd::Framebuffer fb(640, 480);
  bd::FrameView view;
  view.menu.open = true;
  view.menu.index = 2;
  bd::DrawFrame(fb, view);
  CHECK(fb.At(320, 260) == (bd::Color{244, 208, 63, 255}));
}

bd::Palette TestPalette256() {
  bd::Palette palette;
  palette.colors.resize(256, bd::Color{0, 0, 0, 255});
  palette.colors[1] = bd::Color{220, 20, 20, 255};
  palette.colors[2] = bd::Color{20, 180, 40, 255};
  palette.colors[255] = bd::Color{255, 255, 255, 255};
  return palette;
}

synthetic::SynthImage Solid(int index) {
  return synthetic::SynthImage{synthetic::kSampleW, synthetic::kSampleH, std::vector<int16_t>(8, static_cast<int16_t>(index))};
}

void TestMapFiles() {
  CHECK(bd::FixedSpriteSize("maps/alforno.23").width == 84);
  CHECK(bd::FixedSpriteSize("Blood.CSP").height == 90);
  CHECK(bd::FixedSpriteSize("molotov.csp").width == 32);
  CHECK(bd::FixedSpriteSize("molotov.csp").height == 35);
  CHECK(bd::FixedSpriteSize("res/sample.csp").width == 0);
  const auto fixed_root = std::filesystem::temp_directory_path() / "beatdown-engine-fixed-sprite";
  std::filesystem::remove_all(fixed_root);
  std::filesystem::create_directories(fixed_root / "res");
  CHECK(synthetic::WriteBytes(fixed_root / "BEATDOWN.DAT", synthetic::SampleDat()).empty());
  CHECK(synthetic::WriteBytes(fixed_root / "res" / "blood.csp", synthetic::SampleCsp()).empty());
  bd::Viewer fixed_view;
  CHECK(fixed_view.SetData(fixed_root.string()).empty());
  const std::string fixed_error = fixed_view.Select("res/blood.csp", 0, true, true);
  CHECK(fixed_error.find("group size") != std::string::npos);
  std::filesystem::remove_all(fixed_root);

  const auto name = bd::TilesetFileName("Chicago.til");
  CHECK(name);
  CHECK(name.value == "Chicago.cti");
  CHECK(bd::TilesetFileName("LA.til").value == "LA.cti");
  CHECK(!bd::TilesetFileName("LA"));
  CHECK(bd::LightMapFileName("maps/M1.map").value == "M1.lmp");

  const auto image = Solid(1);
  synthetic::SynthDef def;
  def.z = 96;
  def.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  const auto cti = synthetic::MakeCti({def}, {image}, nullptr);
  const auto tiles = bd::ParseCti(cti.data(), cti.size());
  CHECK(tiles);
  CHECK(tiles.value.defs.size() == 1024);
  CHECK(tiles.value.defs[0].z == 96);
  CHECK(tiles.value.defs[0].layer_count == 1);
  CHECK(tiles.value.defs[0].layers[0].width == 4);
  CHECK(tiles.value.defs[0].layers[0].height == 2);
  CHECK(tiles.value.images_a.size() == 1);
  CHECK(tiles.value.images_b.size() == 1);
  CHECK(tiles.value.defs[1].layer_count == 0);

  std::vector<uint8_t> too_many(1024 * 56 + 2, 0);
  too_many[1024 * 56] = 0x59;
  too_many[1024 * 56 + 1] = 0x02;
  CHECK(!bd::ParseCti(too_many.data(), too_many.size()));
  CHECK(!bd::ParseCti(cti.data(), 10));
  auto trailed = cti;
  trailed.push_back(0);
  CHECK(!bd::ParseCti(trailed.data(), trailed.size()));
  auto fat = cti;
  fat[0] = 6;
  CHECK(!bd::ParseCti(fat.data(), fat.size()));

  synthetic::SynthMap spec;
  spec.w = 2;
  spec.h = 1;
  spec.play = {0, 0};
  spec.tileset = "day.til";
  spec.title = "HELLO";
  spec.briefing = "ONE\r\nTWO";
  spec.trailing = {1, 2, 3};
  spec.roofs.push_back(synthetic::SynthRoof{1, 2, 3, 4});
  const auto map_bytes = synthetic::MakeMap(spec);
  const auto map = bd::ParseMap(map_bytes.data(), map_bytes.size());
  CHECK(map);
  CHECK(map.value.version == 10);
  CHECK(map.value.width == 2);
  CHECK(map.value.height == 1);
  CHECK(map.value.Cell(1, 0) == 0);
  CHECK(map.value.tileset == "day.til");
  CHECK(map.value.title == "HELLO");
  CHECK(map.value.briefing == "ONE\r\nTWO");
  CHECK(map.value.trailing == 3);
  CHECK(!map.value.night);
  CHECK(map.value.roofs.size() == 1);
  CHECK(map.value.roofs[0].x1 == 3);
  CHECK(map.value.units.size() == 216);
  CHECK(!map.value.units[0].used);
  CHECK(!bd::ParseMap(map_bytes.data(), 10));

  auto wide = map_bytes;
  wide[2] = 201;
  wide[3] = 0;
  CHECK(!bd::ParseMap(wide.data(), wide.size()));
  auto bad_cell = map_bytes;
  bad_cell[6] = 0x00;
  bad_cell[7] = 0x04;
  CHECK(!bd::ParseMap(bad_cell.data(), bad_cell.size()));

  const auto lmp = synthetic::MakeLmp(8, {{0, 1}});
  CHECK(lmp.size() == 40000);
  CHECK(bd::ParseLmp(lmp.data(), lmp.size()));
  CHECK(!bd::ParseLmp(lmp.data(), lmp.size() - 1));
  CHECK(!bd::ParseLmp(lmp.data(), lmp.size() + 1));
  const auto lut = synthetic::MakeGamelt();
  CHECK(bd::ParseGamelt(lut.data(), lut.size()));
  CHECK(!bd::ParseGamelt(lut.data(), lut.size() - 1));
  std::vector<uint8_t> tr(65536, 0);
  CHECK(bd::ParseGametr(tr.data(), tr.size()));
  CHECK(!bd::ParseGametr(tr.data(), tr.size() - 1));

  auto bmp = synthetic::MakeBmp(2, 2, synthetic::GamePalette(), {1, 2, 1, 2});
  bmp[10] = 0xff;
  bmp[11] = 0xff;
  bmp.insert(bmp.end(), 8, 0xab);
  const auto ignored = bd::ParseBmpImage(bmp.data(), bmp.size());
  CHECK(ignored);
  CHECK(ignored.value.indices[0] == 1);
  CHECK(ignored.value.indices[1] == 2);
}

void TestMapDraw() {
  const auto red = Solid(1);
  const auto green = Solid(2);
  synthetic::SynthImage dark = Solid(255);
  synthetic::SynthDef ground;
  ground.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  synthetic::SynthDef cover;
  cover.index = 1;
  cover.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  cover.layers.push_back(synthetic::SynthLayer{1, 0, 0, 4, 2, 1, 1});
  synthetic::SynthDef left;
  left.index = 2;
  left.layers.push_back(synthetic::SynthLayer{0, 0, 32, 4, 2, 0, 0});
  synthetic::SynthDef right;
  right.index = 3;
  right.layers.push_back(synthetic::SynthLayer{1, 0, -32, 4, 2, 0, 0});
  synthetic::SynthDef roof;
  roof.index = 4;
  roof.flags = 0x04;
  roof.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  roof.layers.push_back(synthetic::SynthLayer{1, 0, 0, 4, 2, 4, 0});
  synthetic::SynthDef blocked;
  blocked.index = 5;
  blocked.flags = 0x21;
  blocked.z = 96;
  blocked.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  synthetic::SynthDef anim;
  anim.index = 6;
  anim.flags = 0x200;
  anim.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  std::vector<synthetic::SynthDef> defs = {ground, cover, left, right, roof, blocked, anim};
  for (int extra = 7; extra <= 12; ++extra) {
    synthetic::SynthDef step;
    step.index = extra;
    step.layers.push_back(synthetic::SynthLayer{static_cast<uint16_t>(extra == 7 ? 1 : 0), 0, 0, 4, 2, 0, 0});
    defs.push_back(step);
  }
  const std::vector<synthetic::SynthImage> set_b = {dark, dark};
  const auto cti = synthetic::MakeCti(defs, {red, green}, &set_b);
  const auto tiles = bd::ParseCti(cti.data(), cti.size());
  CHECK(tiles);

  synthetic::SynthMap order;
  order.w = 2;
  order.h = 2;
  order.play = {1, 3, 2, 0};
  auto map = bd::ParseMap(synthetic::MakeMap(order).data(), synthetic::MakeMap(order).size());
  CHECK(map);
  bd::MapRenderer renderer;
  CHECK(renderer.Load(std::move(map.value), tiles.value, TestPalette256(), nullptr, nullptr, nullptr).empty());
  bd::Framebuffer fb(96, 64);
  CHECK(renderer.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(0, 0) == (bd::Color{20, 180, 40, 255}));
  CHECK(fb.At(0, 24) == (bd::Color{20, 180, 40, 255}));

  const bd::HoverCell hit = renderer.Hit(32, 24, 0);
  CHECK(hit.on);
  CHECK(hit.x == 0);
  CHECK(hit.y == 0);
  CHECK(!renderer.Hit(0, 0, 0).on);
  const bd::HoverCell blocked_hit = renderer.Hit(32, 24, 0);
  CHECK(blocked_hit.flags == 0);

  synthetic::SynthMap flagged;
  flagged.w = 1;
  flagged.h = 1;
  flagged.play = {5};
  auto flagged_map = bd::ParseMap(synthetic::MakeMap(flagged).data(), synthetic::MakeMap(flagged).size());
  bd::MapRenderer flags;
  CHECK(flags.Load(std::move(flagged_map.value), tiles.value, TestPalette256(), nullptr, nullptr, nullptr).empty());
  const bd::HoverCell cell = flags.Hit(32, 24, 0);
  CHECK(cell.on);
  CHECK(cell.def == 5);
  CHECK(cell.flags == 0x21);
  CHECK(cell.z == 96);
  CHECK(flags.SpecCamera().x == 32);
  CHECK(flags.SpecCamera().y == -24);
  const bd::MapCamera clamped = flags.Clamp(flags.SpecCamera(), 640, 480);
  CHECK(clamped.x == 0);
  CHECK(clamped.y == 0);

  synthetic::SynthMap roof_map;
  roof_map.w = 1;
  roof_map.h = 1;
  roof_map.play = {4};
  roof_map.roofs.push_back(synthetic::SynthRoof{0, 0, 0, 1});
  auto open_roof = bd::ParseMap(synthetic::MakeMap(roof_map).data(), synthetic::MakeMap(roof_map).size());
  bd::MapRenderer roofs;
  CHECK(roofs.Load(std::move(open_roof.value), tiles.value, TestPalette256(), nullptr, nullptr, nullptr).empty());
  CHECK(roofs.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(0, 0) == (bd::Color{20, 180, 40, 255}));
  roof_map.units.push_back(synthetic::SynthUnit{0, 0, 0, 0, 0, 10});
  auto shut = bd::ParseMap(synthetic::MakeMap(roof_map).data(), synthetic::MakeMap(roof_map).size());
  CHECK(shut);
  CHECK(shut.value.units[0].used);
  CHECK(shut.value.units[0].hp == 10);
  bd::MapRenderer hidden;
  CHECK(hidden.Load(std::move(shut.value), tiles.value, TestPalette256(), nullptr, nullptr, nullptr).empty());
  CHECK(hidden.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(0, 0) == (bd::Color{220, 20, 20, 255}));

  synthetic::SynthMap spin;
  spin.w = 1;
  spin.h = 1;
  spin.play = {6};
  auto spin_map = bd::ParseMap(synthetic::MakeMap(spin).data(), synthetic::MakeMap(spin).size());
  bd::MapRenderer animated;
  CHECK(animated.Load(std::move(spin_map.value), tiles.value, TestPalette256(), nullptr, nullptr, nullptr).empty());
  CHECK(animated.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(0, 0) == (bd::Color{220, 20, 20, 255}));
  CHECK(animated.Draw(fb, bd::MapCamera{0, 0}, 180).empty());
  CHECK(fb.At(0, 0) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthDef night0;
  night0.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  synthetic::SynthDef night1;
  night1.index = 1;
  night1.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 1});
  synthetic::SynthDef night2;
  night2.index = 2;
  night2.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 2});
  synthetic::SynthDef night3;
  night3.index = 3;
  night3.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 3});
  const std::vector<synthetic::SynthImage> night_b = {dark, dark};
  const auto night_cti = synthetic::MakeCti({night0, night1, night2, night3}, {red, green}, &night_b);
  const auto night_tiles = bd::ParseCti(night_cti.data(), night_cti.size());
  CHECK(night_tiles);
  synthetic::SynthMap night;
  night.w = 2;
  night.h = 2;
  night.play = {0, 1, 2, 3};
  night.night = true;
  auto night_map = bd::ParseMap(synthetic::MakeMap(night).data(), synthetic::MakeMap(night).size());
  CHECK(night_map);
  CHECK(night_map.value.night);
  const auto lmp_bytes = synthetic::MakeLmp(0, {{0, 1}});
  const auto lmp = bd::ParseLmp(lmp_bytes.data(), lmp_bytes.size());
  const auto lut_bytes = synthetic::MakeGamelt();
  const auto lut = bd::ParseGamelt(lut_bytes.data(), lut_bytes.size());
  CHECK(lmp);
  CHECK(lut);
  bd::MapRenderer lit;
  CHECK(lit.Load(night_map.value, night_tiles.value, TestPalette256(), &lmp.value, &lut.value, nullptr).empty());
  CHECK(lit.Draw(fb, bd::MapCamera{-32, 0}, 0).empty());
  CHECK(fb.At(32, 0) == (bd::Color{20, 180, 40, 255}));
  CHECK(fb.At(64, 24) == (bd::Color{220, 20, 20, 255}));
  CHECK(fb.At(0, 24) == (bd::Color{255, 255, 255, 255}));
  CHECK(fb.At(32, 48) == (bd::Color{0, 0, 0, 255}));

  night.night = false;
  auto day_map = bd::ParseMap(synthetic::MakeMap(night).data(), synthetic::MakeMap(night).size());
  bd::MapRenderer day;
  CHECK(day.Load(std::move(day_map.value), night_tiles.value, TestPalette256(), nullptr, nullptr, nullptr).empty());
  CHECK(day.Draw(fb, bd::MapCamera{-32, 0}, 0).empty());
  CHECK(fb.At(32, 48) == (bd::Color{220, 20, 20, 255}));

  const auto overview = lit.Overview(1, 4096, 0);
  CHECK(overview);
  CHECK(overview.value.width > 0);
  CHECK(overview.value.height > 0);
  const auto shrunk = lit.Overview(2, 4096, 0);
  CHECK(shrunk);
  const int expect_w = overview.value.width / 2 > 0 ? overview.value.width / 2 : 1;
  CHECK(shrunk.value.width == expect_w);
  bd::BenchStats stats;
  CHECK(lit.Bench(3, 64, 48, stats).empty());
  CHECK(stats.frames == 3);
  CHECK(stats.avg_ms >= 0);
  CHECK(stats.p95_ms >= 0);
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
  TestMapFiles();
  TestMapDraw();
  return g_failed;
}
