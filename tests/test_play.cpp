#include "engine/play.hpp"
#include "engine/script.hpp"
#include "engine/mapview.hpp"

#include "synthetic.hpp"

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
  return palette;
}

bd::Tileset MakeTiles(const std::vector<synthetic::SynthDef>& defs) {
  const std::vector<int16_t> ground(8, 1);
  const auto bytes = synthetic::MakeCti(defs, {synthetic::SynthImage{4, 2, ground}}, nullptr);
  return bd::ParseCti(bytes.data(), bytes.size()).value;
}

bd::MissionMap MakeMission(int w, int h, std::vector<uint16_t> play, std::vector<synthetic::SynthUnit> units) {
  synthetic::SynthMap spec;
  spec.w = static_cast<uint16_t>(w);
  spec.h = static_cast<uint16_t>(h);
  spec.play = std::move(play);
  spec.units = std::move(units);
  const auto bytes = synthetic::MakeMap(spec);
  return bd::ParseMap(bytes.data(), bytes.size()).value;
}

synthetic::SynthDef Def(int index, uint16_t flags) {
  synthetic::SynthDef def;
  def.index = index;
  def.z = 96;
  def.flags = flags;
  def.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  return def;
}

synthetic::SynthUnit PlayerAt(int slot, int cell_x, int cell_y) {
  synthetic::SynthUnit unit;
  unit.slot = slot;
  unit.x = static_cast<uint16_t>(cell_x * 33);
  unit.y = static_cast<uint16_t>(cell_y * 33);
  unit.owner = 0;
  unit.hp = 10;
  unit.max_hp = 10;
  return unit;
}

void TestFlagsAndFacing() {
  CHECK(bd::HasMoveBits(0x11, 0x11));
  CHECK(bd::HasMoveBits(0x09, 0x09));
  CHECK(bd::HasMoveBits(0x39, 0x21));
  CHECK(!bd::HasMoveBits(0x10, 0x11));
  CHECK(!bd::HasMoveBits(0x08, 0x09));
  CHECK(bd::FacingForStep(1, 0) == 0);
  CHECK(bd::FacingForStep(1, 1) == 1);
  CHECK(bd::FacingForStep(0, 1) == 2);
  CHECK(bd::FacingForStep(-1, 1) == 3);
  CHECK(bd::FacingForStep(-1, 0) == 4);
  CHECK(bd::FacingForStep(-1, -1) == 5);
  CHECK(bd::FacingForStep(0, -1) == 6);
  CHECK(bd::FacingForStep(1, -1) == 7);

  const uint16_t open[3] = {0, 0, 0};
  const bd::Route straight = bd::FindRoute(3, 1, open, nullptr, 0, 0, 2, 0);
  CHECK(straight.reached);
  CHECK(straight.cells.size() == 3);
  const uint16_t edge[3] = {0, 0x11, 0};
  CHECK(!bd::FindRoute(3, 1, edge, nullptr, 0, 0, 2, 0).reached);
  const uint16_t bare[3] = {0, 0x10, 0};
  CHECK(bd::FindRoute(3, 1, bare, nullptr, 0, 0, 2, 0).reached);
  const uint16_t dest[2] = {0, 0x21};
  CHECK(!bd::FindRoute(2, 1, dest, nullptr, 0, 0, 1, 0).reached);
  const uint16_t gate[3] = {0, 0x21, 0};
  CHECK(bd::FindRoute(3, 1, gate, nullptr, 2, 0, 0, 0).reached);
  CHECK(!bd::FindRoute(3, 1, gate, nullptr, 0, 0, 2, 0).reached);
  const uint16_t solid[3] = {0, 0x39, 0};
  CHECK(!bd::FindRoute(3, 1, solid, nullptr, 0, 0, 2, 0).reached);
  std::vector<uint16_t> wide(40, 0);
  CHECK(bd::FindRoute(40, 1, wide.data(), nullptr, 0, 0, 39, 0).reached);
  std::vector<uint16_t> huge(600, 0);
  CHECK(!bd::FindRoute(600, 1, huge.data(), nullptr, 0, 0, 599, 0).reached);
  int roll = 0;
  CHECK(bd::NextRand(1, roll) != 1);
  CHECK(roll == 41);
  CHECK(bd::IdleGap(20000, roll) == 20000 - 41);
  CHECK(bd::IdleGap(1, roll) == 0);
}

void TestAroundFence() {
  // A fence: 0x11 on x=3, y=0..2 closes the +x edge of those cells.
  std::vector<uint16_t> play(8 * 5, 0);
  for (int y = 0; y <= 2; ++y) {
    play[static_cast<size_t>(y * 8 + 3)] = 1;
  }
  const bd::Tileset tiles = MakeTiles({Def(0, 0), Def(1, 0x11)});
  bd::Playfield playfield;
  playfield.Reset(MakeMission(8, 5, play, {PlayerAt(0, 1, 1)}), tiles, bd::PlaceholderTiming());
  CHECK(playfield.note().find("pathing.md") != std::string::npos);

  const bd::UnitPlace place = bd::PlaceUnit(33, 33, 96);
  const int hx = (place.left + bd::kSelectX0 + place.left + bd::kSelectX1) / 2;
  const int hy = (place.top + bd::kSelectY0 + place.top + bd::kSelectY1) / 2;
  playfield.Click(hx, hy, false);
  CHECK(playfield.selected(0));

  CHECK(playfield.Order(6, 1, false));
  const std::vector<bd::GridCell> path = playfield.route(0);
  CHECK(path.size() >= 2);
  bool detour = false;
  int prev_x = 1;
  int prev_y = 1;
  for (const bd::GridCell& cell : path) {
    const bool crosses = prev_y == cell.y && prev_y <= 2 && ((prev_x == 3 && cell.x == 4) || (prev_x == 4 && cell.x == 3));
    CHECK(!crosses);
    if (cell.y != 1) {
      detour = true;
    }
    prev_x = cell.x;
    prev_y = cell.y;
  }
  CHECK(detour);
  CHECK(playfield.state(0) == 1);
  CHECK(playfield.step_ms(0) == bd::kPlaceholderWalkStepMs);
  CHECK(playfield.facing(0) == bd::FacingForStep(path.front().x - 1, path.front().y - 1));

  const int step = playfield.step_ms(0);
  playfield.Tick(step - 1);
  CHECK(playfield.cell_x(0) == 1);
  int guard = 0;
  int seen_x = 1;
  int seen_y = 1;
  while (!playfield.idle(0) && guard < 40) {
    playfield.Tick(step);
    const int x = playfield.cell_x(0);
    const int y = playfield.cell_y(0);
    const bool crosses = seen_y == y && y <= 2 && ((seen_x == 3 && x == 4) || (seen_x == 4 && x == 3));
    CHECK(!crosses);
    seen_x = x;
    seen_y = y;
    ++guard;
  }
  CHECK(playfield.idle(0));
  CHECK(playfield.cell_x(0) == 6);
  CHECK(playfield.cell_y(0) == 1);
  CHECK(playfield.state(0) == 0);
  CHECK(guard > 2);
}

void TestOccupiedWait() {
  bd::UnitTiming timing = bd::PlaceholderTiming();
  timing.rows[0].walk_step_ms = 800;
  const bd::Tileset tiles = MakeTiles({Def(0, 0)});
  synthetic::SynthUnit mover = PlayerAt(0, 0, 0);
  synthetic::SynthUnit blocker = PlayerAt(1, 2, 1);
  bd::Playfield playfield;
  playfield.Reset(MakeMission(6, 3, std::vector<uint16_t>(18, 0), {mover, blocker}), tiles, timing);

  const bd::UnitPlace mover_box = bd::PlaceUnit(0, 0, 96);
  playfield.Click(mover_box.left + 30, mover_box.top + 20, false);
  CHECK(playfield.Order(4, 0, false));
  CHECK(!playfield.route(0).empty());

  playfield.Tick(bd::kOrderGapMs);
  playfield.Deselect();
  const bd::UnitPlace block_box = bd::PlaceUnit(2 * 33, 33, 96);
  playfield.Click(block_box.left + 30, block_box.top + 20, false);
  CHECK(playfield.Order(2, 0, false));

  // The mover's first step ends at t=800. By then the blocker has crossed into (2,0).
  playfield.Tick(800 - bd::kOrderGapMs);
  CHECK(playfield.waiting(0));
  CHECK(playfield.cell_x(0) == 1);
  CHECK(playfield.state(0) == 0);
  CHECK(playfield.cell_x(1) == 2);
  CHECK(playfield.cell_y(1) == 0);

  playfield.Tick(bd::kPlayerWaitMs);
  // now is 800 + 2000 = 2800. Player re-paths only once more than 2000 ms have passed.
  CHECK(playfield.waiting(0));
  playfield.Tick(1);
  CHECK(!playfield.waiting(0));
  CHECK(playfield.idle(0));
  CHECK(playfield.cell_x(0) == 1);
}

void TestStepTimeAndOrders() {
  const bd::Tileset tiles = MakeTiles({Def(0, 0)});
  bd::UnitTiming timing = bd::PlaceholderTiming();
  timing.rows[0].walk_step_ms = 290;
  timing.rows[0].run_step_ms = 220;
  synthetic::SynthUnit walker = PlayerAt(0, 0, 0);
  synthetic::SynthUnit runner = PlayerAt(1, 0, 2);
  runner.running = 1;
  synthetic::SynthUnit other = PlayerAt(2, 2, 2);
  bd::Playfield playfield;
  playfield.Reset(MakeMission(4, 4, std::vector<uint16_t>(16, 0), {walker, runner, other}), tiles, timing);

  playfield.Click(0, 0, false);
  // Hit the walker. Its box is around the sprite, not the cell origin.
  const bd::UnitPlace walker_box = bd::PlaceUnit(0, 0, 96);
  playfield.Deselect();
  playfield.Click(walker_box.left + 30, walker_box.top + 20, false);
  CHECK(playfield.selected(0));
  CHECK(!playfield.selected(1));
  CHECK(playfield.Order(1, 1, false));
  CHECK(playfield.step_ms(0) == 290);
  CHECK(playfield.facing(0) == 1);
  playfield.Stop();
  CHECK(playfield.idle(0));
  playfield.Tick(bd::kOrderGapMs);

  playfield.Deselect();
  const bd::UnitPlace run_box = bd::PlaceUnit(0, 66, 96);
  playfield.Click(run_box.left + 30, run_box.top + 20, false);
  CHECK(playfield.selected(1));
  CHECK(playfield.Order(1, 2, false));
  CHECK(playfield.step_ms(1) == 220);
  CHECK(playfield.running(1));
  CHECK(playfield.facing(1) == 0);
  playfield.Tick(219);
  CHECK(playfield.cell_x(1) == 0);
  playfield.Tick(1);
  CHECK(playfield.cell_x(1) == 1);
  CHECK(playfield.idle(1));

  playfield.Deselect();
  playfield.Tick(bd::kOrderGapMs);
  playfield.Click(walker_box.left + 30, walker_box.top + 20, false);
  CHECK(playfield.Order(2, 0, false));
  playfield.Tick(10);
  playfield.Stop();
  CHECK(playfield.idle(0));
  CHECK(playfield.state(0) == 0);
  CHECK(playfield.cell_x(0) != 2);

  playfield.Tick(bd::kOrderGapMs);
  playfield.Order(1, 0, false);
  playfield.Tick(bd::kOrderGapMs);
  CHECK(playfield.Order(3, 0, true));
  const std::vector<bd::GridCell> queued = playfield.route(0);
  CHECK(!queued.empty());
  CHECK(queued.back().x == 3);
  CHECK(queued.back().y == 0);

  synthetic::SynthUnit neutral;
  neutral.slot = 128;
  neutral.owner = 4;
  neutral.type = 10;
  neutral.x = 99;
  neutral.y = 0;
  neutral.hp = 10;
  bd::Playfield crowd;
  crowd.Reset(MakeMission(4, 1, std::vector<uint16_t>(4, 0), {PlayerAt(0, 0, 0), neutral}), tiles, timing);
  const bd::UnitPlace neutral_box = bd::PlaceUnit(99, 0, 96);
  crowd.Click(neutral_box.left + 30, neutral_box.top + 20, false);
  CHECK(crowd.selected_count() == 0);

  synthetic::SynthUnit dying = PlayerAt(0, 0, 0);
  dying.state = 0x16;
  dying.hp = 4;
  bd::Playfield hurt;
  hurt.Reset(MakeMission(2, 1, std::vector<uint16_t>(2, 0), {dying}), tiles, timing);
  const bd::UnitPlace dying_box = bd::PlaceUnit(0, 0, 96);
  hurt.Click(dying_box.left + 30, dying_box.top + 20, false);
  CHECK(!hurt.selected(0));
}

void TestSelectGroups() {
  const bd::Tileset tiles = MakeTiles({Def(0, 0)});
  synthetic::SynthUnit a = PlayerAt(0, 0, 0);
  synthetic::SynthUnit b = PlayerAt(1, 2, 0);
  bd::Playfield playfield;
  playfield.Reset(MakeMission(4, 1, std::vector<uint16_t>(4, 0), {a, b}), tiles, bd::PlaceholderTiming());
  const bd::UnitPlace box_a = bd::PlaceUnit(0, 0, 96);
  const bd::UnitPlace box_b = bd::PlaceUnit(66, 0, 96);
  playfield.Click(box_a.left + 30, box_a.top + 20, false);
  playfield.Click(box_b.left + 30, box_b.top + 20, true);
  CHECK(playfield.selected(0));
  CHECK(playfield.selected(1));
  playfield.Click(box_a.left + 30, box_a.top + 20, true);
  CHECK(!playfield.selected(0));
  CHECK(playfield.selected(1));

  playfield.Deselect();
  const int x0 = std::min(box_a.left, box_b.left) + bd::kSelectX0 - 2;
  const int y0 = std::min(box_a.top, box_b.top) + bd::kSelectY0 - 2;
  const int x1 = std::max(box_a.left, box_b.left) + bd::kSelectX1 + 2;
  const int y1 = std::max(box_a.top, box_b.top) + bd::kSelectY1 + 2;
  playfield.Box(x0, y0, x1, y1, false);
  CHECK(playfield.selected(0));
  CHECK(playfield.selected(1));

  playfield.Deselect();
  CHECK(playfield.Cycle(1) == 0);
  CHECK(playfield.selected(0));
  CHECK(playfield.Cycle(1) == 1);
  CHECK(playfield.selected(1));
  CHECK(!playfield.selected(0));
  CHECK(playfield.Cycle(-1) == 0);

  playfield.Group(1, true);
  playfield.Deselect();
  CHECK(playfield.selected_count() == 0);
  playfield.Group(1, false);
  CHECK(playfield.selected(0));
  CHECK(!playfield.selected(1));
  CHECK(playfield.group_index() == 1);
  playfield.Group(0, false);
  CHECK(playfield.selected(0));
}

void TestScript() {
  const auto script = bd::Script::Parse("0 cursor 12 34\n0 button a down\n16 button a up\n32 axis leftx -0.5\n");
  CHECK(script);
  CHECK(script.value.end_ms() == 32);
  bd::Script live = std::move(script.value);
  live.AdvanceTo(0);
  CHECK(live.pad().cursor_set);
  CHECK(live.pad().cursor_x == 12.f);
  CHECK(live.pad().button[SDL_CONTROLLER_BUTTON_A]);
  live.AdvanceTo(16);
  CHECK(!live.pad().button[SDL_CONTROLLER_BUTTON_A]);
  live.AdvanceTo(32);
  CHECK(live.pad().axis[SDL_CONTROLLER_AXIS_LEFTX] == -0.5f);
  CHECK(!bd::Script::Parse("nope\n"));
  CHECK(!bd::Script::Parse("0 key a down\n"));

  const auto orders = bd::Script::Parse("0 select 1,2,3\n0 attack 35\n16 move 10,4\n");
  CHECK(orders);
  bd::Script ordered = std::move(orders.value);
  ordered.AdvanceTo(0);
  const std::vector<bd::ScriptOrder> first = ordered.TakeOrders();
  CHECK(first.size() == 2);
  CHECK(first[0].kind == bd::ScriptOrder::Kind::Select);
  CHECK(first[0].ids.size() == 3);
  CHECK(first[0].ids[0] == 1 && first[0].ids[2] == 3);
  CHECK(first[1].kind == bd::ScriptOrder::Kind::Attack);
  CHECK(first[1].ids.size() == 1 && first[1].ids[0] == 35);
  CHECK(!ordered.pad().cursor_set);
  ordered.AdvanceTo(16);
  const std::vector<bd::ScriptOrder> second = ordered.TakeOrders();
  CHECK(second.size() == 1);
  CHECK(second[0].kind == bd::ScriptOrder::Kind::Move);
  CHECK(second[0].x == 10 && second[0].y == 4);

  const auto killed = bd::Script::Parse("0 kill 32\n");
  CHECK(killed);
  CHECK(killed.value.has_kill());
  CHECK(!script.value.has_kill());
}

void TestAimAndPixels() {
  const synthetic::PlayAim aim = synthetic::ComputePlayAim();
  const bd::UnitPlace place = bd::PlaceUnit(synthetic::kPlayUnitX * 33, synthetic::kPlayUnitY * 33, 96);
  const int box_cx = (place.left + bd::kSelectX0 + place.left + bd::kSelectX1) / 2;
  const int box_cy = (place.top + bd::kSelectY0 + place.top + bd::kSelectY1) / 2;
  CHECK(aim.camera_x == box_cx - aim.cursor_x);
  CHECK(aim.camera_y == box_cy - aim.cursor_y);
  CHECK(aim.cursor_x > 24 && aim.cursor_x < 616);
  CHECK(aim.cursor_y > 24 && aim.cursor_y < 456);
  CHECK(aim.goal_cursor_x > 24 && aim.goal_cursor_x < 616);
  CHECK(aim.goal_cursor_y > 24 && aim.goal_cursor_y < 456);
  const int hit_x = aim.camera_x + aim.cursor_x;
  const int hit_y = aim.camera_y + aim.cursor_y;
  CHECK(hit_x >= place.left + bd::kSelectX0 && hit_x <= place.left + bd::kSelectX1);
  CHECK(hit_y >= place.top + bd::kSelectY0 && hit_y <= place.top + bd::kSelectY1);

  std::vector<uint16_t> cells(static_cast<size_t>(synthetic::kPlayW * synthetic::kPlayH), 0);
  for (int y = synthetic::kPlayWallY0; y <= synthetic::kPlayWallY1; ++y) {
    cells[static_cast<size_t>(y * synthetic::kPlayW + synthetic::kPlayWallX)] = 1;
  }
  const bd::Tileset tiles = MakeTiles({Def(0, 0), Def(1, 0x11)});
  bd::MapRenderer renderer;
  CHECK(renderer
            .Load(MakeMission(synthetic::kPlayW, synthetic::kPlayH, cells, {PlayerAt(0, synthetic::kPlayUnitX, synthetic::kPlayUnitY)}),
                  tiles, TestPalette(), nullptr, nullptr, nullptr)
            .empty());
  const bd::MapCamera clamped = renderer.Clamp(bd::MapCamera{aim.camera_x, aim.camera_y}, 640, 480);
  CHECK(clamped.x == aim.camera_x);
  CHECK(clamped.y == aim.camera_y);
  const bd::HoverCell goal = renderer.Hit(aim.camera_x + aim.goal_cursor_x, aim.camera_y + aim.goal_cursor_y, 0);
  CHECK(goal.on);
  CHECK(goal.x == synthetic::kPlayGoalX);
  CHECK(goal.y == synthetic::kPlayGoalY);

  const auto marker = synthetic::MarkerFrame(84, 90, {synthetic::Mark{42, 70, 1}});
  const auto banks_raw = synthetic::MakeContainer({synthetic::MakeBank({{0, marker}})});
  auto banks = bd::ParseBankContainer(banks_raw.data(), banks_raw.size());
  CHECK(banks);
  const auto blood = synthetic::MakeCsp(8, std::vector<std::vector<uint8_t>>(8, synthetic::EmptyRecord()));
  const auto pools = synthetic::MakeCsp(8, std::vector<std::vector<uint8_t>>(64, synthetic::EmptyRecord()));
  const auto bottles = synthetic::MakeCsp(8, std::vector<std::vector<uint8_t>>(64, synthetic::EmptyRecord()));
  auto blood_frames = bd::ParseCsp(blood.data(), blood.size(), 84, 90);
  auto pool_frames = bd::ParseCsp(pools.data(), pools.size(), 84, 90);
  auto bottle_frames = bd::ParseCsp(bottles.data(), bottles.size(), 32, 35);
  CHECK(blood_frames);
  CHECK(pool_frames);
  CHECK(bottle_frames);
  bd::UnitLayer layer;
  CHECK(layer
            .TakeBanks(std::move(banks.value.banks), std::move(blood_frames.value.frames), std::move(pool_frames.value.frames),
                       std::move(bottle_frames.value.frames), bd::PlaceholderTiming(), TestPalette())
            .empty());
  CHECK(renderer.SetUnitLayer(std::move(layer)).empty());

  bd::Playfield playfield;
  playfield.Reset(renderer.map(), renderer.tiles(), bd::PlaceholderTiming());
  playfield.Click(hit_x, hit_y, false);
  CHECK(playfield.selected(0));
  renderer.ApplyPoses(playfield.Poses());
  bd::Framebuffer fb(640, 480);
  CHECK(renderer.Draw(fb, bd::MapCamera{aim.camera_x, aim.camera_y}, 0).empty());
  const int corner_x = place.left + bd::kSelectX0 - aim.camera_x;
  const int corner_y = place.top + bd::kSelectY0 - aim.camera_y;
  CHECK(fb.At(corner_x, corner_y) == bd::kSelectColor);

  CHECK(playfield.Order(synthetic::kPlayGoalX, synthetic::kPlayGoalY, false));
  bd::DrawPathMarks(fb, aim.camera_x, aim.camera_y, playfield.marks());
  CHECK(fb.At(aim.goal_cursor_x, aim.goal_cursor_y) == bd::kPathColor);

  const bd::PathBenchStats bench = bd::BenchPaths(renderer.map(), renderer.tiles(), 8);
  CHECK(bench.units == 8);
  CHECK(bench.reached == 8);
}

} // namespace

int TestPlay() {
  TestFlagsAndFacing();
  TestAroundFence();
  TestOccupiedWait();
  TestStepTimeAndOrders();
  TestSelectGroups();
  TestScript();
  TestAimAndPixels();
  return g_failed;
}
