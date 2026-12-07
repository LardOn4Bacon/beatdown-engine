#include "engine/datadir.hpp"
#include "engine/mapview.hpp"
#include "engine/png.hpp"
#include "engine/units.hpp"

#include "synthetic.hpp"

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

bd::Palette TestPalette() {
  bd::Palette palette;
  palette.colors.resize(256, bd::Color{0, 0, 0, 255});
  palette.colors[1] = bd::Color{220, 20, 20, 255};
  palette.colors[2] = bd::Color{20, 180, 40, 255};
  palette.colors[255] = bd::Color{255, 255, 255, 255};
  return palette;
}

std::vector<uint8_t> EffectFile(int width, int height, int count, const std::vector<std::pair<int, synthetic::Mark>>& marks) {
  std::vector<std::vector<uint8_t>> records(static_cast<size_t>(count), synthetic::EmptyRecord());
  for (const auto& mark : marks) {
    records[static_cast<size_t>(mark.first)] = synthetic::MarkerFrame(width, height, {mark.second});
  }
  return synthetic::MakeCsp(8, records);
}

bd::UnitLayer LayerFrom(const std::vector<std::vector<uint8_t>>& banks, const std::vector<uint8_t>& blood,
                        const std::vector<uint8_t>& pools, const std::vector<uint8_t>& bottles, bd::UnitTiming timing) {
  const auto container = synthetic::MakeContainer(banks);
  auto parsed = bd::ParseBankContainer(container.data(), container.size());
  auto blood_frames = bd::ParseCsp(blood.data(), blood.size(), bd::kAlfornoWidth, bd::kAlfornoHeight);
  auto pool_frames = bd::ParseCsp(pools.data(), pools.size(), bd::kAlfornoWidth, bd::kAlfornoHeight);
  auto bottle_frames = bd::ParseCsp(bottles.data(), bottles.size(), bd::kMolotovWidth, bd::kMolotovHeight);
  bd::UnitLayer layer;
  if (!parsed || !blood_frames || !pool_frames || !bottle_frames) {
    return layer;
  }
  layer.TakeBanks(std::move(parsed.value.banks), std::move(blood_frames.value.frames), std::move(pool_frames.value.frames),
                  std::move(bottle_frames.value.frames), std::move(timing), TestPalette());
  return layer;
}

void TestPlacementAndTiming() {
  const bd::UnitPlace flat = bd::PlaceUnit(0, 0, 96);
  CHECK(flat.cell_x == 0);
  CHECK(flat.cell_y == 0);
  CHECK(flat.qx == 0);
  CHECK(flat.qy == -96);
  CHECK(flat.left == -9);
  CHECK(flat.top == -57);
  CHECK(flat.left + bd::kUnitFootX == 33);
  CHECK(flat.top + bd::kUnitFootY == 13);

  const bd::UnitPlace sub = bd::PlaceUnit(1 * 33 + 5, 2 * 33 + 7, 96);
  CHECK(sub.cell_x == 1);
  CHECK(sub.cell_y == 2);
  CHECK(sub.qx == (1 - 2) * 32);
  CHECK(sub.qy == (1 + 2) * 24 - 96);
  CHECK(sub.left == -42);
  CHECK(sub.top == 23);

  CHECK(bd::UnitBank(0, 0) == 0);
  CHECK(bd::UnitBank(1, 0) == 10);
  CHECK(bd::UnitBank(3, 9) == 39);
  CHECK(bd::UnitBank(4, 10) == 40);
  CHECK(bd::UnitBank(4, 17) == 47);
  CHECK(bd::UnitBank(0, 10) == -1);
  CHECK(bd::UnitBank(4, 9) == -1);

  CHECK(bd::ChooseAction(0, false, false).slot == 0);
  CHECK(bd::ChooseAction(1, false, true).slot == 1);
  CHECK(bd::ChooseAction(2, true, false).slot == 1);
  CHECK(bd::ChooseAction(1, true, true).slot == 3);
  CHECK(bd::ChooseAction(4, false, false).slot == 2);
  const bd::ActionChoice dying = bd::ChooseAction(0x16, false, false);
  CHECK(dying.slot == 4);
  CHECK(!dying.lock_corpse);
  const bd::ActionChoice dead = bd::ChooseAction(0x17, false, false);
  CHECK(dead.slot == 4);
  CHECK(dead.lock_corpse);
  CHECK(dead.bloodspt);
  CHECK(bd::ChooseAction(0x18, false, false).bloodspt);
  CHECK(!bd::ChooseAction(9, false, false).known);

  CHECK(bd::kUnitTimingFileOffset == 0x32550);
  std::array<uint16_t, 13> signed_row{};
  for (int word = 0; word < bd::kUnitTimingSignatureWords; ++word) {
    signed_row[static_cast<size_t>(word)] = bd::kUnitTimingSignature[word];
  }
  const auto exe = synthetic::MakeTimingExe(signed_row, bd::kUnitTimingFileOffset);
  const auto timing = bd::ParseUnitTiming(exe.data(), exe.size());
  CHECK(timing);
  CHECK(timing.value.from_exe);
  CHECK(timing.value.rows[0].think_ms == 60);
  CHECK(timing.value.rows[0].walk_frame_ms == 63);
  CHECK(timing.value.rows[0].run_frame_ms == 62);
  CHECK(timing.value.rows[0].idle_frame_ms == 80);
  CHECK(timing.value.rows[0].walk_step_ms == 290);
  CHECK(timing.value.rows[0].run_step_ms == 220);
  CHECK(timing.value.rows[0].idle_pause_ms == 20000);
  CHECK(bd::PeriodForSlot(timing.value.rows[0], 2) == 60);
  CHECK(bd::PeriodForSlot(timing.value.rows[0], 4) == bd::kDeathFrameMs);
  CHECK(!bd::ParseUnitTiming(exe.data(), 32));
  CHECK(!bd::ParseUnitTiming(exe.data(), static_cast<size_t>(bd::kUnitTimingFileOffset) + 10));
  auto mismatched = signed_row;
  mismatched[0] = 1;
  const auto wrong = synthetic::MakeTimingExe(mismatched, bd::kUnitTimingFileOffset);
  CHECK(!bd::ParseUnitTiming(wrong.data(), wrong.size()));
  const std::vector<uint8_t> garbage(static_cast<size_t>(bd::kUnitTimingFileOffset) + bd::kUnitTimingBytes, 0xab);
  CHECK(!bd::ParseUnitTiming(garbage.data(), garbage.size()));

  bd::UnitTimingRow paced;
  paced.think_ms = 100;
  paced.walk_frame_ms = 100;
  paced.run_frame_ms = 40;
  paced.idle_frame_ms = 80;
  paced.walk_step_ms = 200;
  paced.run_step_ms = 90;
  CHECK(bd::FramesAdvanced(0, 100) == 0);
  CHECK(bd::FramesAdvanced(100, 100) == 0);
  CHECK(bd::FramesAdvanced(101, 100) == 1);
  CHECK(bd::FramesAdvanced(200, 100) == 1);
  CHECK(bd::FramesAdvanced(201, 100) == 2);
  CHECK(bd::AnimFrame(0, 101, 100) == 1);
  CHECK(bd::PeriodForSlot(paced, 0) == 80);
  CHECK(bd::PeriodForSlot(paced, 1) == 100);
  CHECK(bd::PeriodForSlot(paced, 2) == 100);
  CHECK(bd::PeriodForSlot(paced, 4) == bd::kDeathFrameMs);
  CHECK(bd::FramesAdvanced(121, bd::kBleedFrameMs, true) == 1);
  CHECK(bd::FramesAdvanced(120, bd::kBleedFrameMs, true) == 0);
  CHECK(bd::FramesAdvanced(33, bd::kDeathFrameMs) == 0);
  CHECK(bd::FramesAdvanced(34, bd::kDeathFrameMs) == 1);
  CHECK(bd::AnimFrame(0, 101, bd::PeriodForSlot(paced, 2)) == 1);
  CHECK(bd::AttackMuzzle(1));
  CHECK(bd::AttackMuzzle(3));
  CHECK(bd::AttackMuzzle(5));
  CHECK(!bd::AttackMuzzle(2));
  CHECK(!bd::AttackMuzzle(4));

  const bd::DemoPose start = bd::DemoPoseAt(paced, 0, 2);
  CHECK(start.slot == 0);
  CHECK(start.frame == 0);
  CHECK(start.dir == 2);
  const bd::DemoPose idle_end = bd::DemoPoseAt(paced, 639, 2);
  CHECK(idle_end.slot == 0);
  CHECK(idle_end.frame == 7);
  const bd::DemoPose walk = bd::DemoPoseAt(paced, 640, 2);
  CHECK(walk.slot == 1);
  CHECK(walk.frame == 0);
  CHECK(walk.dir == 2);
  // idle 640 + walk 800 + attack 800 + run 320 + death 33*8 = 2824.
  const bd::DemoPose corpse = bd::DemoPoseAt(paced, 2824, 0);
  CHECK(corpse.corpse);
  CHECK(corpse.blood);
  CHECK(corpse.frame == 7);
  CHECK(corpse.overlay_frame == 0);
  const bd::DemoPose pool = bd::DemoPoseAt(paced, 2824 + 34, 0);
  CHECK(pool.corpse);
  CHECK(pool.overlay_frame == 1);
  const bd::DemoPose turned = bd::DemoPoseAt(paced, 3088, 2);
  CHECK(turned.slot == 0);
  CHECK(turned.frame == 0);
  CHECK(turned.dir == 3);

  const auto tiny = synthetic::EncodeRecord(4, 2, synthetic::SampleFrame0());
  const std::vector<uint8_t> body(tiny.begin() + 2, tiny.end());
  CHECK(!bd::DecodeRleFrame(body.data(), body.size(), bd::kAlfornoHeight, bd::kAlfornoWidth));
}

void TestRecords() {
  synthetic::SynthMap spec;
  spec.w = 1;
  spec.h = 1;
  spec.play = {0};
  synthetic::SynthUnit unit;
  unit.slot = 4;
  unit.x = 40;
  unit.y = 70;
  unit.owner = 1;
  unit.state = 0x17;
  unit.hp = 4;
  unit.max_hp = 9;
  unit.type = 2;
  unit.facing = 5;
  unit.frame = 3;
  unit.running = 1;
  unit.selected = 1;
  unit.effect_kind = 2;
  unit.effect_frame = 6;
  unit.overlay_gate = 7;
  spec.units.push_back(unit);
  const auto bytes = synthetic::MakeMap(spec);
  const auto map = bd::ParseMap(bytes.data(), bytes.size());
  CHECK(map);
  const bd::MapUnit& got = map.value.units[4];
  CHECK(got.used);
  CHECK(got.x == 40);
  CHECK(got.y == 70);
  CHECK(got.owner == 1);
  CHECK(got.state == 0x17);
  CHECK(got.hp == 4);
  CHECK(got.max_hp == 9);
  CHECK(got.type == 2);
  CHECK(got.facing == 5);
  CHECK(got.frame == 3);
  CHECK(got.running == 1);
  CHECK(got.selected == 1);
  CHECK(got.effect_kind == 2);
  CHECK(got.effect_frame == 6);
  CHECK(got.overlay_gate == 7);
  CHECK(!map.value.units[0].used);
}

bd::MissionMap OneMap(int w, int h, const std::vector<synthetic::SynthUnit>& units) {
  synthetic::SynthMap spec;
  spec.w = static_cast<uint16_t>(w);
  spec.h = static_cast<uint16_t>(h);
  spec.play.assign(static_cast<size_t>(w * h), 0);
  spec.units = units;
  const auto bytes = synthetic::MakeMap(spec);
  return bd::ParseMap(bytes.data(), bytes.size()).value;
}

void TestDraw() {
  const bd::UnitTiming timing = bd::PlaceholderTiming();
  const auto marker = synthetic::MarkerFrame(84, 90, {synthetic::Mark{42, 70, 2}, synthetic::Mark{42, 72, 1}});
  const auto walk = synthetic::MarkerFrame(84, 90, {synthetic::Mark{42, 72, 1}});
  const auto corpse = synthetic::MarkerFrame(84, 90, {synthetic::Mark{10, 10, 1}});
  const auto outline = synthetic::MarkerFrame(84, 90, {synthetic::Mark{42, 72, 2}});
  const auto overlap = synthetic::MarkerFrame(84, 90, {synthetic::Mark{50, 80, 1}, synthetic::Mark{18, 56, 2}});
  const auto yellow = synthetic::MarkerFrame(84, 90, {synthetic::Mark{42, 72, 2}});

  std::vector<std::vector<uint8_t>> banks;
  banks.push_back(synthetic::MakeBank({{0, marker}, {1, outline}, {128, walk}, {542, corpse}}));
  for (int i = 1; i < 10; ++i) {
    banks.push_back(synthetic::MakeBank({}));
  }
  banks.push_back(synthetic::MakeBank({{bd::BankRecordIndex(0, 0, 0, 0), yellow}}));

  const auto blood = EffectFile(84, 90, 8, {{0, synthetic::Mark{0, 0, 2}}});
  const auto pools = EffectFile(84, 90, 64, {{11, synthetic::Mark{11, 10, 2}}});
  const auto bottles = EffectFile(32, 35, 64, {{0, synthetic::Mark{0, 0, 2}}});
  bd::UnitLayer layer = LayerFrom(banks, blood, pools, bottles, timing);
  CHECK(layer.bank_count() == 11);

  synthetic::SynthImage ground{4, 2, std::vector<int16_t>(8, 1)};
  synthetic::SynthImage wall{2, 2, std::vector<int16_t>(4, 255)};
  synthetic::SynthDef tile;
  tile.z = 96;
  tile.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  tile.layers.push_back(synthetic::SynthLayer{1, -13, 33, 2, 2, 1, 0});
  const auto tiles = bd::ParseCti(synthetic::MakeCti({tile}, {ground, wall}, nullptr).data(),
                                  synthetic::MakeCti({tile}, {ground, wall}, nullptr).size());
  CHECK(tiles);

  synthetic::SynthUnit standing;
  standing.hp = 8;
  standing.max_hp = 10;
  bd::MapRenderer covered;
  CHECK(covered.Load(OneMap(1, 1, {standing}), tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(covered.SetUnitLayer(LayerFrom(banks, blood, pools, bottles, timing)).empty());
  bd::Framebuffer fb(80, 40);
  CHECK(covered.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(33, 13) == (bd::Color{255, 255, 255, 255}));
  CHECK(fb.At(33, 15) == (bd::Color{220, 20, 20, 255}));

  synthetic::SynthUnit outlined;
  outlined.selected = 1;
  bd::MapRenderer outlines;
  CHECK(outlines.Load(OneMap(1, 1, {outlined}), tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(outlines.SetUnitLayer(LayerFrom(banks, blood, pools, bottles, timing)).empty());
  CHECK(outlines.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(33, 15) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthDef flat;
  flat.z = 96;
  flat.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  const auto flat_tiles =
      bd::ParseCti(synthetic::MakeCti({flat}, {ground}, nullptr).data(), synthetic::MakeCti({flat}, {ground}, nullptr).size());
  CHECK(flat_tiles);

  std::vector<std::vector<uint8_t>> order_banks{synthetic::MakeBank({{0, overlap}})};
  synthetic::SynthUnit rear;
  synthetic::SynthUnit front;
  front.slot = 1;
  front.x = 33;
  bd::MapRenderer order;
  CHECK(order.Load(OneMap(2, 1, {rear, front}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(order.SetUnitLayer(LayerFrom(order_banks, blood, pools, bottles, timing)).empty());
  CHECK(order.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(41, 23) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthUnit red = standing;
  synthetic::SynthUnit green;
  green.slot = 32;
  green.owner = 1;
  green.x = static_cast<uint16_t>(3 * 33);
  bd::MapRenderer owners;
  CHECK(owners.Load(OneMap(4, 1, {red, green}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(owners.SetUnitLayer(LayerFrom(banks, blood, pools, bottles, timing)).empty());
  bd::Framebuffer wide(160, 100);
  CHECK(owners.Draw(wide, bd::MapCamera{0, 0}, 0).empty());
  CHECK(wide.At(33, 15) == (bd::Color{220, 20, 20, 255}));
  CHECK(wide.At(129, 87) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthUnit body;
  body.state = 0x17;
  body.facing = 1;
  body.frame = 3;
  body.x = static_cast<uint16_t>(4 * 33);
  bd::MapRenderer dead;
  CHECK(dead.Load(OneMap(5, 1, {body}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(dead.SetUnitLayer(LayerFrom(banks, blood, pools, bottles, timing)).empty());
  bd::Framebuffer tall(180, 80);
  CHECK(dead.Draw(tall, bd::MapCamera{0, 0}, 0).empty());
  CHECK(tall.At(129, 49) == (bd::Color{220, 20, 20, 255}));
  CHECK(tall.At(130, 49) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthUnit bottle;
  bottle.effect_kind = 2;
  bottle.x = static_cast<uint16_t>(4 * 33);
  std::vector<std::vector<uint8_t>> empty_idle{synthetic::MakeBank({})};
  bd::MapRenderer molotov;
  CHECK(molotov.Load(OneMap(5, 1, {bottle}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(molotov.SetUnitLayer(LayerFrom(empty_idle, blood, pools, bottles, timing)).empty());
  CHECK(molotov.Draw(tall, bd::MapCamera{0, 0}, 0).empty());
  CHECK(tall.At(103, 22) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthUnit spray;
  spray.effect_kind = 1;
  spray.x = static_cast<uint16_t>(4 * 33);
  bd::MapRenderer bled;
  CHECK(bled.Load(OneMap(5, 1, {spray}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(bled.SetUnitLayer(LayerFrom(empty_idle, blood, pools, bottles, timing)).empty());
  CHECK(bled.Draw(tall, bd::MapCamera{0, 0}, 0).empty());
  CHECK(tall.At(119, 39) == (bd::Color{20, 180, 40, 255}));

  synthetic::SynthUnit picked;
  picked.selected = 1;
  picked.hp = 1;
  picked.max_hp = 2;
  picked.x = static_cast<uint16_t>(4 * 33);
  bd::MapRenderer chrome;
  CHECK(chrome.Load(OneMap(5, 1, {picked}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(chrome.SetUnitLayer(LayerFrom(empty_idle, blood, pools, bottles, timing)).empty());
  bd::Framebuffer bars(180, 130);
  CHECK(chrome.Draw(bars, bd::MapCamera{0, 0}, 0).empty());
  CHECK(bars.At(143, 49) == (bd::Color{244, 208, 63, 255}));
  CHECK(bars.At(141, 107) == (bd::Color{20, 180, 40, 255}));
  CHECK(bars.At(160, 107) == (bd::Color{40, 16, 16, 255}));

  synthetic::SynthUnit runner;
  runner.state = 1;
  runner.running = 1;
  bd::MapRenderer gang_run;
  CHECK(gang_run.Load(OneMap(1, 1, {runner}), flat_tiles.value, TestPalette(), nullptr, nullptr, nullptr).empty());
  CHECK(gang_run.SetUnitLayer(LayerFrom(banks, blood, pools, bottles, timing)).empty());
  CHECK(gang_run.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(33, 15) == (bd::Color{220, 20, 20, 255}));

  const auto sheet = bd::RenderAnimSheet(layer, 0, 201);
  CHECK(sheet);
  CHECK(sheet.value.frame[0][0] == 2);
  CHECK(sheet.value.frame[1][0] == 2);
  CHECK(sheet.value.frame[2][0] == 2);
  CHECK(!sheet.value.attack_muzzle);
  CHECK(sheet.value.frame[4][0] == 6);
  CHECK(sheet.value.frame[5][0] == -1);
  CHECK(sheet.value.period_ms[0] == 80);
  CHECK(sheet.value.period_ms[1] == 100);
  CHECK(sheet.value.period_ms[2] == bd::kPlaceholderThinkMs);
  CHECK(sheet.value.period_ms[4] == bd::kDeathFrameMs);
  CHECK(sheet.value.period_ms[5] == 0);
  CHECK(sheet.value.pixels[0] == 40);
}

void TestFixtureLoad() {
  const auto root = std::filesystem::temp_directory_path() / "beatdown-engine-units";
  std::filesystem::remove_all(root);
  CHECK(synthetic::WriteSampleTree(root).empty());
  CHECK(synthetic::WriteUnitDemo(root).empty());
  bd::MapRenderer renderer;
  const bd::UnitRequest request{true, true, false};
  CHECK(bd::LoadMapFiles(renderer, (root / "maps" / "sample.map").string(), root.string(), request).empty());
  CHECK(renderer.units_on());
  CHECK(renderer.unit_count() == 1);
  CHECK(renderer.unit_timing().find("placeholder") != std::string::npos);
  bd::Framebuffer fb(80, 40);
  CHECK(renderer.Draw(fb, bd::MapCamera{0, 0}, 0).empty());
  CHECK(fb.At(33, 13) == (bd::Color{220, 20, 20, 255}));

  bd::UnitLayer anim;
  const bd::UnitLoad loaded = bd::LoadUnitLayer(anim, "", root.string());
  CHECK(loaded.error.empty());
  CHECK(!loaded.missing);
  CHECK(!anim.timing_from_exe);
  const auto sheet = bd::RenderAnimSheet(anim, 0, 0);
  CHECK(sheet);
  CHECK(sheet.value.frame[0][0] == 0);
  CHECK(sheet.value.period_ms[1] == bd::kPlaceholderWalkFrameMs);
  const size_t at = static_cast<size_t>(70 * sheet.value.width + 42) * 4;
  CHECK(sheet.value.pixels[at] == 220);
  CHECK(sheet.value.pixels[at + 1] == 20);
  CHECK(sheet.value.pixels[at + 2] == 20);
  const auto png_path = root / "anim.png";
  CHECK(bd::WritePng(png_path.string(), sheet.value.width, sheet.value.height, sheet.value.pixels.data()));
  const bd::FileBytes png = bd::ReadFileBytes(png_path.string());
  CHECK(png.error.empty());
  CHECK(png.bytes.size() >= 8);
  CHECK(png.bytes[0] == 0x89);
  CHECK(png.bytes[1] == 'P');
  CHECK(png.bytes[2] == 'N');
  CHECK(png.bytes[3] == 'G');

  const std::vector<uint8_t> junk(static_cast<size_t>(bd::kUnitTimingFileOffset) + bd::kUnitTimingBytes, 0xab);
  CHECK(synthetic::WriteBytes(root / "beatdown.exe", junk).empty());
  bd::MapRenderer junk_map;
  CHECK(bd::LoadMapFiles(junk_map, (root / "maps" / "sample.map").string(), root.string(), request).empty());
  CHECK(junk_map.units_on());
  CHECK(junk_map.unit_timing().find("placeholder") != std::string::npos);

  std::array<uint16_t, 13> signed_row{};
  for (int word = 0; word < bd::kUnitTimingSignatureWords; ++word) {
    signed_row[static_cast<size_t>(word)] = bd::kUnitTimingSignature[word];
  }
  CHECK(synthetic::WriteBytes(root / "beatdown.exe", synthetic::MakeTimingExe(signed_row, bd::kUnitTimingFileOffset))
            .empty());
  bd::UnitLayer matched;
  const bd::UnitLoad good = bd::LoadUnitLayer(matched, "", root.string());
  CHECK(good.error.empty());
  CHECK(matched.timing_from_exe);
  CHECK(matched.timing().rows[0].think_ms == 60);
  CHECK(matched.timing().rows[0].walk_frame_ms == 63);
  CHECK(matched.timing().rows[0].run_frame_ms == 62);
  CHECK(matched.timing().rows[0].idle_frame_ms == 80);
  CHECK(matched.timing().rows[0].walk_step_ms == 290);
  CHECK(matched.timing().rows[0].run_step_ms == 220);
  CHECK(matched.timing().rows[0].idle_pause_ms == 20000);
  const auto matched_sheet = bd::RenderAnimSheet(matched, 0, 0);
  CHECK(matched_sheet);
  CHECK(matched_sheet.value.period_ms[1] == 63);
  CHECK(matched_sheet.value.period_ms[2] == 60);
  CHECK(matched_sheet.value.period_ms[4] == bd::kDeathFrameMs);

  std::filesystem::remove(root / "beatdown.exe");
  bd::MapRenderer plain;
  CHECK(bd::LoadMapFiles(plain, (root / "maps" / "sample.map").string(), root.string(), request).empty());
  CHECK(plain.units_on());
  CHECK(plain.unit_timing().find("placeholder") != std::string::npos);
  std::filesystem::remove_all(root);
}

} // namespace

int TestUnits() {
  TestPlacementAndTiming();
  TestRecords();
  TestDraw();
  TestFixtureLoad();
  return g_failed;
}
