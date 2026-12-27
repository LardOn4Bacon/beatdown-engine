#include "engine/mapview.hpp"
#include "engine/play.hpp"
#include "engine/sfx.hpp"

#include "synthetic.hpp"

#include <cmath>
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

bd::Tileset OpenTiles() {
  synthetic::SynthDef def;
  def.index = 0;
  def.z = 96;
  def.flags = 0;
  def.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  const std::vector<int16_t> ground(8, 1);
  const auto bytes = synthetic::MakeCti({def}, {synthetic::SynthImage{4, 2, ground}}, nullptr);
  return bd::ParseCti(bytes.data(), bytes.size()).value;
}

bd::MissionMap Mission(int w, int h, std::vector<synthetic::SynthUnit> units) {
  synthetic::SynthMap spec;
  spec.w = static_cast<uint16_t>(w);
  spec.h = static_cast<uint16_t>(h);
  spec.play.assign(static_cast<size_t>(w * h), 0);
  spec.units = std::move(units);
  const auto bytes = synthetic::MakeMap(spec);
  return bd::ParseMap(bytes.data(), bytes.size()).value;
}

synthetic::SynthUnit Man(int slot, int cell_x, int cell_y, int owner, int type, int hp) {
  synthetic::SynthUnit unit;
  unit.slot = slot;
  unit.x = static_cast<uint16_t>(cell_x * 33);
  unit.y = static_cast<uint16_t>(cell_y * 33);
  unit.owner = static_cast<uint8_t>(owner);
  unit.type = static_cast<uint8_t>(type);
  unit.hp = static_cast<int16_t>(hp);
  unit.max_hp = static_cast<int16_t>(hp);
  return unit;
}

void Select(bd::Playfield& play, int cell_x, int cell_y) {
  const bd::UnitPlace box = bd::PlaceUnit(cell_x * 33, cell_y * 33, 96);
  play.Click(box.left + 42, box.top + 40, false);
}

void Steps(bd::Playfield& play, int n) {
  for (int i = 0; i < n; ++i) {
    play.Tick(bd::kSimTickMs);
  }
}

void TestWalkSpeed() {
  const bd::UnitTiming timing = bd::ShippedTiming();
  CHECK(timing.rows[0].walk_step_ms == 290);
  CHECK(std::abs(bd::CellsPerSecond(290) - (1000.0 / 290.0)) < 1e-12);
  for (int type = 0; type < bd::kUnitTimingRows; ++type) {
    const bd::UnitTimingRow& row = timing.rows[static_cast<size_t>(type)];
    CHECK(row.walk_step_ms == bd::kShippedTypes[type].walk_step_ms);
    CHECK(row.run_step_ms == bd::kShippedTypes[type].run_step_ms);
    CHECK(std::abs(bd::CellsPerSecond(row.walk_step_ms) - 1000.0 / row.walk_step_ms) < 1e-9);
    CHECK(std::abs(bd::CellsPerSecond(row.run_step_ms) - 1000.0 / row.run_step_ms) < 1e-9);
  }

  const bd::Tileset tiles = OpenTiles();
  bd::Playfield straight;
  straight.Reset(Mission(6, 4, {Man(0, 1, 1, 0, 0, 120)}), tiles, timing);
  Select(straight, 1, 1);
  CHECK(straight.Order(2, 1, false));
  CHECK(straight.step_ms(0) == 290);
  straight.Tick(289);
  CHECK(straight.cell_x(0) == 1);
  straight.Tick(1);
  CHECK(straight.cell_x(0) == 2);
  CHECK(straight.cell_y(0) == 1);
  const double seconds = 290.0 / 1000.0;
  CHECK(std::abs((1.0 / seconds) - bd::CellsPerSecond(timing.rows[0].walk_step_ms)) < 1e-9);

  bd::Playfield diagonal;
  diagonal.Reset(Mission(6, 4, {Man(0, 1, 1, 0, 0, 120)}), tiles, timing);
  Select(diagonal, 1, 1);
  diagonal.Tick(bd::kOrderGapMs);
  CHECK(diagonal.Order(2, 2, false));
  CHECK(diagonal.step_ms(0) == 290);
  diagonal.Tick(290);
  CHECK(diagonal.cell_x(0) == 2);
  CHECK(diagonal.cell_y(0) == 2);

  synthetic::SynthUnit runner = Man(0, 1, 1, 0, 11, 60);
  runner.running = 1;
  bd::Playfield ran;
  ran.Reset(Mission(6, 3, {runner}), tiles, timing);
  Select(ran, 1, 1);
  CHECK(ran.Order(2, 1, false));
  CHECK(ran.step_ms(0) == 270);
  ran.Tick(270);
  CHECK(ran.cell_x(0) == 2);
  CHECK(std::abs(bd::CellsPerSecond(270) - (1000.0 / 270.0)) < 1e-12);
}

void TestMeleeKill() {
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  synthetic::SynthUnit queen = Man(0, 3, 3, 0, 2, 180);
  synthetic::SynthUnit thug = Man(32, 4, 3, 1, 7, 10);
  bd::Playfield play;
  play.Reset(Mission(10, 8, {queen, thug}), tiles, timing);
  Select(play, 3, 3);
  CHECK(play.Attack(32));
  CHECK(play.state(0) == 3);
  Steps(play, 80);
  CHECK(play.hp(32) <= 0);
  CHECK(play.state(32) >= 0x16);
  CHECK(play.alive(1) == 0);
  CHECK(play.score(0) == 500 + 100);
  CHECK(play.seed() != 0);
}

void TestMolotov() {
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  synthetic::SynthUnit ill = Man(0, 2, 5, 0, 3, 80);
  synthetic::SynthUnit centre = Man(132, 5, 5, 4, 11, 100);
  synthetic::SynthUnit north = Man(133, 5, 4, 4, 11, 100);
  synthetic::SynthUnit east = Man(134, 6, 5, 4, 11, 100);
  synthetic::SynthUnit south = Man(135, 5, 6, 4, 11, 100);
  centre.order = 11;
  north.order = 11;
  east.order = 11;
  south.order = 11;
  bd::Playfield play;
  play.Reset(Mission(12, 12, {ill, centre, north, east, south}), tiles, timing);
  Select(play, 2, 5);
  CHECK(play.Attack(132));
  Steps(play, 200);
  CHECK(play.bombs() >= 1);
  CHECK(play.hp(132) == 100 - (60 + 10));
  CHECK(play.hp(133) == 100 - 60);
  CHECK(play.hp(134) == 100 - 60);
  CHECK(play.hp(135) == 100);
}

void TestAiEngages() {
  const bd::Tileset tiles = OpenTiles();
  bd::Playfield play;
  play.Reset(Mission(10, 8, {Man(0, 2, 2, 0, 9, 130), Man(32, 4, 2, 1, 9, 130)}), tiles, bd::ShippedTiming());
  CHECK(play.computer_gangs() == 4);
  CHECK(!play.computer_run(0));
  CHECK(play.computer_run(1));
  Steps(play, 4);
  CHECK(play.order_of(32) == 0x12);
  CHECK(play.state(32) == 3 || play.hp(0) < 130);
}

void TestEconomy() {
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  synthetic::SynthUnit ped = Man(128, 2, 2, 4, 11, 60);
  ped.cash = 10;
  ped.cash_cap = 100;
  bd::Playfield play;
  play.Reset(Mission(8, 6, {ped}), tiles, timing);
  CHECK(play.cash(128) == 10);
  play.Tick(bd::kNeutralRegenMs);
  CHECK(play.cash(128) == 15);
  CHECK(play.hp(128) == 60);

  synthetic::SynthUnit leader = Man(0, 2, 2, 0, 0, 120);
  leader.cash = 600;
  leader.cash_cap = 1500;
  bd::Playfield hire;
  hire.Reset(Mission(8, 8, {leader}), tiles, timing);
  Select(hire, 2, 2);
  CHECK(hire.Recruit(3));
  CHECK(hire.cash(0) == 0);
  CHECK(hire.unit_type(1) == 3);
  CHECK(hire.hp(1) == 80);
  CHECK(hire.cash(1) == 0);
  CHECK(hire.alive(0) == 2);
  CHECK(!hire.Recruit(3));

  synthetic::SynthUnit mugger = Man(0, 2, 2, 0, 0, 120);
  mugger.cash_cap = 1500;
  synthetic::SynthUnit mark = Man(132, 3, 2, 4, 11, 60);
  mark.cash = 40;
  mark.cash_cap = 100;
  bd::Playfield steal;
  steal.Reset(Mission(8, 6, {mugger, mark}), tiles, timing);
  Select(steal, 2, 2);
  steal.Tick(50);
  CHECK(steal.Mug(132));
  CHECK(steal.cash(0) == 40);
  CHECK(steal.cash(132) == 0);
  CHECK(steal.score(0) == 100 + 5 * 40);
}

void TestMeleeClosesDiagonal() {
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  // (1,1) paths to the first free neighbour of (3,3), which is the diagonal (2,2).
  synthetic::SynthUnit pipe = Man(0, 1, 1, 0, 8, 110);
  synthetic::SynthUnit foe = Man(32, 3, 3, 1, 7, 10);
  bd::Playfield play;
  // Rival AI off so the target stays on (3,3) and the approach ends on the diagonal.
  play.Reset(Mission(8, 8, {pipe, foe}), tiles, timing, false);
  CHECK(play.score(0) == 100);
  Select(play, 1, 1);
  CHECK(play.Attack(32));
  const int before = play.hp(32);
  Steps(play, 120);
  // combat.md section 6: a player melee unit walks to the nearest free
  // neighbour and then stands idle. It does not strike.
  CHECK(play.hp(32) == before);
  CHECK(play.state(0) == 0);
  const int dx = std::abs(play.cell_x(0) - 3);
  const int dy = std::abs(play.cell_y(0) - 3);
  CHECK(dx <= 1);
  CHECK(dy <= 1);
  CHECK(dx == 1);
  CHECK(dy == 1);
  CHECK(play.score(0) == 100);
  const std::string line = play.DebugLine(0);
  CHECK(line.find("cash ") != std::string::npos);
  CHECK(line.find("score 100") != std::string::npos);
  CHECK(play.DebugLine(32).find("cash ") != std::string::npos);
}

void TestChaseGivesUp() {
  synthetic::SynthDef open;
  open.index = 0;
  open.z = 96;
  open.flags = 0;
  open.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  synthetic::SynthDef wall;
  wall.index = 1;
  wall.z = 96;
  wall.flags = 0x39;
  wall.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  const std::vector<int16_t> ground(8, 1);
  const auto bytes = synthetic::MakeCti({open, wall}, {synthetic::SynthImage{4, 2, ground}}, nullptr);
  const bd::Tileset tiles = bd::ParseCti(bytes.data(), bytes.size()).value;
  synthetic::SynthMap spec;
  spec.w = 16;
  spec.h = 3;
  spec.play.assign(16 * 3, 0);
  for (int y = 0; y < 3; ++y) {
    spec.play[static_cast<size_t>(y * 16 + 2)] = 1;
    spec.play[static_cast<size_t>(y * 16 + 3)] = 1;
  }
  // 13 cells is 429 px, past the 350 px repeat, so the order re-paths and drops.
  spec.units = {Man(0, 14, 1, 0, 0, 120), Man(32, 1, 1, 1, 8, 110)};
  const auto map_bytes = synthetic::MakeMap(spec);
  bd::Playfield field;
  field.Reset(bd::ParseMap(map_bytes.data(), map_bytes.size()).value, tiles, bd::ShippedTiming());
  Steps(field, 40);
  CHECK(field.order_of(32) == 0);
  CHECK(field.state(32) != 3);
  CHECK(field.hp(0) == 120);
  CHECK(field.cell_x(32) == 1);
}

void TestUnreachableRangedGivesUp() {
  synthetic::SynthDef open;
  open.index = 0;
  open.z = 96;
  open.flags = 0;
  open.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  synthetic::SynthDef wall;
  wall.index = 1;
  wall.z = 96;
  wall.flags = 0x39;
  wall.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  const std::vector<int16_t> ground(8, 1);
  const auto bytes = synthetic::MakeCti({open, wall}, {synthetic::SynthImage{4, 2, ground}}, nullptr);
  const bd::Tileset tiles = bd::ParseCti(bytes.data(), bytes.size()).value;
  std::vector<uint16_t> cells(16 * 3, 0);
  for (int y = 0; y < 3; ++y) {
    cells[static_cast<size_t>(y * 16 + 2)] = 1;
    cells[static_cast<size_t>(y * 16 + 3)] = 1;
  }
  synthetic::SynthMap spec;
  spec.w = 16;
  spec.h = 3;
  spec.play = cells;
  // 13 cells is past 350 px, and the wall blocks the walk, so the 10 re-paths run out.
  spec.units = {Man(0, 14, 1, 0, 0, 120), Man(35, 1, 1, 1, 6, 80)};
  const auto map_bytes = synthetic::MakeMap(spec);
  bd::Playfield field;
  field.Reset(bd::ParseMap(map_bytes.data(), map_bytes.size()).value, tiles, bd::ShippedTiming());
  Steps(field, 80);
  CHECK(field.hp(0) == 120);
  CHECK(field.order_of(35) == 0);
  CHECK(field.state(35) != 3);
  CHECK(field.cell_x(35) == 1);
}

void TestMultiplayerStands() {
  const bd::Tileset tiles = OpenTiles();
  bd::Playfield play;
  play.Reset(Mission(8, 6, {Man(0, 2, 2, 0, 9, 130), Man(32, 3, 2, 1, 9, 130)}), tiles, bd::ShippedTiming(), false);
  CHECK(play.computer_gangs() == 0);
  Steps(play, 30);
  CHECK(play.order_of(32) == 0);
  CHECK(play.cell_x(32) == 3);
  CHECK(play.cell_x(0) == 2);
}

void TestDefaultCamera() {
  const bd::Tileset tiles = OpenTiles();
  bd::Palette palette;
  palette.colors.resize(256, bd::Color{0, 0, 0, 255});
  bd::MapRenderer renderer;
  CHECK(renderer.Load(Mission(24, 20, {Man(0, 8, 10, 0, 0, 120)}), tiles, palette, nullptr, nullptr, nullptr).empty());
  const bd::MapCamera cam = renderer.DefaultCamera(640, 480);
  const bd::UnitPlace place = bd::PlaceUnit(8 * 33, 10 * 33, 0);
  const int cx = place.left + (bd::kSelectX0 + bd::kSelectX1) / 2;
  const int cy = place.top + (bd::kSelectY0 + bd::kSelectY1) / 2;
  CHECK(cx >= cam.x);
  CHECK(cx < cam.x + 640);
  CHECK(cy >= cam.y);
  CHECK(cy < cam.y + 480);
  const bd::MapCamera spec = renderer.Clamp(renderer.SpecCamera(), 640, 480);
  CHECK(cam.x != spec.x || cam.y != spec.y);
}

void TestGroupAttack() {
  // combat.md 2.4: every selected member gets the same cell. Melee members who
  // are not adjacent walk there and then stand idle. They do not strike.
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  bd::Playfield melee;
  // Rival AI off, so the target does not hit back and restart a player cycle.
  melee.Reset(Mission(12, 12, {Man(0, 3, 5, 0, 7, 100), Man(1, 3, 8, 0, 7, 100), Man(2, 7, 5, 0, 7, 100),
                               Man(32, 4, 5, 1, 10, 200)}),
              tiles, timing, false);
  melee.SelectIds({0, 1, 2});
  CHECK(melee.selected_count() == 3);
  CHECK(melee.Attack(32));
  CHECK(melee.state(0) == 3);
  CHECK(melee.state(1) == 3);
  CHECK(melee.state(2) == 3);
  Steps(melee, 200);
  CHECK(melee.cell_x(1) != 3 || melee.cell_y(1) != 8);
  CHECK(melee.cell_x(2) != 7 || melee.cell_y(2) != 5);
  CHECK(melee.state(1) == 0);
  CHECK(melee.state(2) == 0);
  // Only the adjacent thug swings once. Type 10 has defense 0, so the hit is 14.
  CHECK(melee.hp(32) == 200 - 14);
  CHECK(melee.state(0) == 0);

  synthetic::SynthUnit near = Man(0, 2, 2, 0, 9, 130);
  synthetic::SynthUnit mid = Man(1, 2, 5, 0, 9, 130);
  synthetic::SynthUnit far = Man(2, 2, 8, 0, 9, 130);
  near.ammo = 8;
  mid.ammo = 8;
  far.ammo = 8;
  bd::Playfield guns;
  guns.Reset(Mission(12, 12, {near, mid, far, Man(32, 6, 2, 1, 10, 100)}), tiles, timing, false);
  guns.SelectIds({0, 1, 2});
  CHECK(guns.Attack(32));
  CHECK(guns.state(0) == 3);
  CHECK(guns.state(1) == 3);
  CHECK(guns.state(2) == 3);
  Steps(guns, 120);
  // One cycle, one bullet of 20 from each gunman. The order does not repeat.
  CHECK(guns.hp(32) == 100 - 60);
  CHECK(guns.ammo(0) == 7);
  CHECK(guns.ammo(1) == 7);
  CHECK(guns.ammo(2) == 7);
  CHECK(guns.state(0) != 3);
  CHECK(guns.state(1) != 3);
  CHECK(guns.state(2) != 3);
}

void TestDebugKill() {
  const bd::Tileset tiles = OpenTiles();
  bd::Playfield play;
  play.Reset(Mission(8, 6, {Man(0, 2, 2, 0, 7, 100), Man(32, 4, 2, 1, 7, 80)}), tiles, bd::ShippedTiming(), false);
  CHECK(play.alive(1) == 1);
  CHECK(play.DebugKill(32));
  CHECK(play.hp(32) == 0);
  CHECK(play.alive(1) == 0);
  play.Tick(bd::kSimTickMs);
  CHECK(play.state(32) == 0x16);
  CHECK(!play.DebugKill(32));
}

void TestRecordHp() {
  // m1-notes.md section 1. Placed hp and max hp are the record, not the type table.
  // Table values: Thug 100, Pipeguy 110, Gunman 130. M1 reds are 110/120/120.
  // Yellows sit at 50-80. Pipeguy cash cap on a record can be 400, table 600.
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  CHECK(timing.ForType(7).max_hp == 100);
  CHECK(timing.ForType(8).max_hp == 110);
  CHECK(timing.ForType(8).cash_cap == 600);
  CHECK(timing.ForType(9).max_hp == 130);
  synthetic::SynthUnit red0 = Man(0, 2, 2, 0, 7, 110);
  red0.cash = 100;
  red0.cash_cap = 600;
  synthetic::SynthUnit red1 = Man(1, 3, 2, 0, 7, 120);
  synthetic::SynthUnit pipe = Man(2, 4, 2, 0, 8, 120);
  pipe.cash = 390;
  pipe.cash_cap = 400;
  synthetic::SynthUnit broke = Man(3, 5, 2, 0, 8, 65);
  broke.cash = 0;
  broke.cash_cap = 0;
  synthetic::SynthUnit raw = Man(4, 6, 2, 0, 7, 80);
  raw.max_hp = 0;
  synthetic::SynthUnit yel80 = Man(32, 2, 5, 1, 7, 80);
  synthetic::SynthUnit yel70 = Man(33, 3, 5, 1, 7, 70);
  synthetic::SynthUnit yel50 = Man(34, 4, 5, 1, 7, 50);
  synthetic::SynthUnit gun = Man(35, 5, 5, 1, 9, 70);
  gun.ammo = 0;
  gun.max_hp = 70;
  bd::Playfield play;
  play.Reset(Mission(12, 8, {red0, red1, pipe, broke, raw, yel80, yel70, yel50, gun}), tiles, timing, false);
  CHECK(play.hp(0) == 110);
  CHECK(play.max_hp(0) == 110);
  CHECK(play.hp(1) == 120);
  CHECK(play.hp(2) == 120);
  CHECK(play.max_hp(2) == 120);
  CHECK(play.hp(32) == 80);
  CHECK(play.hp(33) == 70);
  CHECK(play.hp(34) == 50);
  CHECK(play.hp(35) == 70);
  CHECK(play.max_hp(35) == 70);
  CHECK(play.ammo(35) == 0);
  CHECK(play.hp(4) == 80);
  CHECK(play.max_hp(4) == 0);
  play.SelectIds({0});
  CHECK(play.GiveCash(2));
  CHECK(play.cash(2) == 400);
  CHECK(play.cash(0) == 90);
  CHECK(!play.GiveCash(3));
  CHECK(play.cash(3) == 0);
  CHECK(play.cash(0) == 90);
}

void TestComputerFlag() {
  // economy.md and m1-notes.md: single-player start sets gangs 1-4, never gang 0.
  const bd::Tileset tiles = OpenTiles();
  bd::Playfield play;
  play.Reset(Mission(6, 4, {Man(0, 1, 1, 0, 7, 110)}), tiles, bd::ShippedTiming());
  CHECK(!play.computer_run(0));
  CHECK(play.computer_run(1));
  CHECK(play.computer_run(2));
  CHECK(play.computer_run(3));
  CHECK(play.computer_run(4));
  CHECK(play.computer_gangs() == 4);
  bd::Playfield mp;
  mp.Reset(Mission(6, 4, {Man(0, 1, 1, 0, 7, 110), Man(32, 3, 1, 1, 7, 80)}), tiles, bd::ShippedTiming(), false);
  CHECK(mp.computer_gangs() == 0);
  CHECK(!mp.computer_run(0));
  CHECK(!mp.computer_run(1));
  CHECK(!mp.computer_run(4));
  Steps(mp, 20);
  CHECK(mp.order_of(32) == 0);
  CHECK(mp.cell_x(32) == 3);
}

void TestSightAggro() {
  // ai.md section 3 and m1-notes.md section 3. On sight, 350 px, first slot, idle until then.
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();

  bd::Playfield near;
  synthetic::SynthUnit seen = Man(32, 12, 2, 1, 9, 70);
  seen.ammo = 0;
  near.Reset(Mission(16, 6, {Man(0, 2, 2, 0, 7, 110), seen}), tiles, timing);
  CHECK(near.order_of(32) == 0);
  CHECK(near.state(32) == 0);
  CHECK(near.ammo(32) == 0);
  Steps(near, 4);
  // 10 cells is 330 px. The gunman picks slot 0 and the gang AI sets ammo to 20.
  CHECK(near.order_of(32) == 0x12);
  CHECK(near.ammo(32) == 20);
  CHECK(near.cell_x(32) == 12);

  bd::Playfield far;
  far.Reset(Mission(18, 6, {Man(0, 2, 2, 0, 7, 110), Man(32, 13, 2, 1, 9, 70)}), tiles, timing);
  Steps(far, 20);
  // 11 cells is 363 px, past 350. The yellow stays idle.
  CHECK(far.order_of(32) == 0);
  CHECK(far.state(32) == 0);
  CHECK(far.cell_x(32) == 13);
  CHECK(far.hp(0) == 110);
  CHECK(far.ammo(32) == 0);

  bd::Playfield diagonal;
  diagonal.Reset(Mission(14, 14, {Man(0, 2, 2, 0, 7, 110), Man(32, 10, 10, 1, 7, 80)}), tiles, timing);
  Steps(diagonal, 20);
  // 8 cells on each axis is 373 px. A square of 350 px would still see them.
  CHECK(diagonal.order_of(32) == 0);
  CHECK(diagonal.cell_x(32) == 10);
  CHECK(diagonal.cell_y(32) == 10);

  bd::Playfield prefer;
  synthetic::SynthUnit gun = Man(32, 6, 5, 1, 9, 70);
  gun.ammo = 0;
  prefer.Reset(Mission(12, 12, {Man(0, 6, 8, 0, 7, 110), Man(1, 7, 5, 0, 7, 120), gun}), tiles, timing);
  Steps(prefer, 40);
  // Slot 0 is 99 px away, slot 1 is 33 px and closer. Scan order picks slot 0.
  CHECK(prefer.order_of(32) == 0x12);
  CHECK(prefer.hp(0) < 110);
  CHECK(prefer.hp(1) == 120);

  bd::Playfield ill_near;
  ill_near.Reset(Mission(16, 6, {Man(0, 2, 2, 0, 7, 110), Man(32, 11, 2, 1, 3, 80)}), tiles, timing);
  Steps(ill_near, 4);
  // 9 cells is 297 px, inside the Illinator's 310.
  CHECK(ill_near.order_of(32) == 0x12);
  bd::Playfield ill_far;
  ill_far.Reset(Mission(16, 6, {Man(0, 2, 2, 0, 7, 110), Man(32, 12, 2, 1, 3, 80)}), tiles, timing);
  Steps(ill_far, 12);
  // 10 cells is 330 px. A thug would aggro; an Illinator does not.
  CHECK(ill_far.order_of(32) == 0);
  CHECK(ill_far.cell_x(32) == 12);

  bd::Playfield group;
  group.Reset(Mission(24, 8, {Man(0, 2, 2, 0, 7, 110), Man(32, 20, 2, 1, 7, 80), Man(33, 20, 3, 1, 8, 65),
                             Man(34, 21, 2, 1, 7, 70)}),
              tiles, timing);
  Steps(group, 30);
  CHECK(group.order_of(32) == 0);
  CHECK(group.order_of(33) == 0);
  CHECK(group.order_of(34) == 0);
  CHECK(group.cell_x(32) == 20);
  CHECK(group.cell_y(33) == 3);
  CHECK(group.cell_x(34) == 21);
  CHECK(group.hp(0) == 110);

  synthetic::SynthUnit patrol = Man(32, 18, 2, 1, 7, 80);
  patrol.wp_count = 2;
  patrol.wp_mode = 0;
  patrol.waypoints[0] = 2 * 200 + 18;
  patrol.waypoints[1] = 2 * 200 + 16;
  patrol.waits[0] = 200;
  patrol.waits[1] = 200;
  bd::Playfield route;
  route.Reset(Mission(24, 6, {Man(0, 2, 2, 0, 7, 110), patrol}), tiles, timing);
  CHECK(route.order_of(32) == 0);
  CHECK(route.cell_x(32) == 18);
  Steps(route, 8);
  CHECK(route.order_of(32) == 0);
  CHECK(route.cell_x(32) == 18);
  Steps(route, 40);
  CHECK(route.order_of(32) == 0);
  CHECK(route.cell_x(32) < 18);
  CHECK(route.hp(0) == 110);

  bd::Playfield mates;
  mates.Reset(Mission(20, 16, {Man(0, 2, 5, 0, 7, 110), Man(32, 12, 5, 1, 7, 80), Man(33, 12, 11, 1, 7, 80)}), tiles,
              timing);
  Steps(mates, 8);
  CHECK(mates.order_of(32) == 0x12);
  // 198 px from a fighting mate, and 385 px from the player, so the join is the mate rule.
  CHECK(mates.order_of(33) == 0x12);

  bd::Playfield apart;
  apart.Reset(Mission(20, 16, {Man(0, 2, 5, 0, 7, 110), Man(32, 12, 5, 1, 7, 80), Man(33, 12, 12, 1, 7, 80)}), tiles,
              timing);
  Steps(apart, 8);
  CHECK(apart.order_of(32) == 0x12);
  // 231 px from the mate and 402 px from the player. Neither rule wakes this one.
  CHECK(apart.order_of(33) == 0);
  CHECK(apart.cell_x(33) == 12);

  bd::Playfield diag_mate;
  diag_mate.Reset(Mission(20, 16, {Man(0, 2, 5, 0, 7, 110), Man(32, 10, 5, 1, 7, 80), Man(33, 15, 10, 1, 7, 80)}),
                  tiles, timing);
  Steps(diag_mate, 8);
  CHECK(diag_mate.order_of(32) == 0x12);
  // 165 px on each axis is 233 px. Inside a square of 198, outside the 198 px circle.
  CHECK(diag_mate.order_of(33) == 0);
  CHECK(diag_mate.cell_x(33) == 15);
}

void TestSightWallBlocksAggro() {
  synthetic::SynthDef open;
  open.index = 0;
  open.z = 96;
  open.flags = 0;
  open.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  synthetic::SynthDef wall;
  wall.index = 1;
  wall.z = 96;
  // Sight master plus a +x edge. No movement master, so the cell can still be walked.
  wall.flags = 0x12;
  wall.layers.push_back(synthetic::SynthLayer{0, 0, 0, 4, 2, 0, 0});
  const std::vector<int16_t> ground(8, 1);
  const auto bytes = synthetic::MakeCti({open, wall}, {synthetic::SynthImage{4, 2, ground}}, nullptr);
  const bd::Tileset tiles = bd::ParseCti(bytes.data(), bytes.size()).value;
  synthetic::SynthMap spec;
  spec.w = 8;
  spec.h = 6;
  spec.play.assign(48, 0);
  spec.play[static_cast<size_t>(2 * 8 + 3)] = 1;
  synthetic::SynthUnit gun = Man(32, 4, 2, 1, 9, 70);
  gun.ammo = 0;
  spec.units = {Man(0, 2, 2, 0, 7, 110), gun};
  const auto map_bytes = synthetic::MakeMap(spec);
  bd::Playfield blocked;
  blocked.Reset(bd::ParseMap(map_bytes.data(), map_bytes.size()).value, tiles, bd::ShippedTiming());
  Steps(blocked, 30);
  // 66 px apart, but the sight edge is between them.
  CHECK(blocked.order_of(32) == 0);
  CHECK(blocked.ammo(32) == 0);
  CHECK(blocked.hp(0) == 110);
  CHECK(blocked.cell_x(32) == 4);

  spec.play[static_cast<size_t>(2 * 8 + 3)] = 0;
  const auto open_bytes = synthetic::MakeMap(spec);
  bd::Playfield clear;
  clear.Reset(bd::ParseMap(open_bytes.data(), open_bytes.size()).value, tiles, bd::ShippedTiming());
  Steps(clear, 8);
  CHECK(clear.order_of(32) == 0x12);
  CHECK(clear.ammo(32) == 20);
}

void TestIdleRetaliation() {
  // combat.md 2.1 and m1-notes.md section 6. An idle player swings back once.
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  bd::Playfield play;
  play.Reset(Mission(8, 6, {Man(0, 3, 3, 0, 7, 110), Man(32, 4, 3, 1, 7, 6)}), tiles, timing);
  CHECK(play.order_of(0) == 0);
  CHECK(play.state(0) == 0);
  bool swung = false;
  bool fight_order = false;
  for (int i = 0; i < 160; ++i) {
    play.Tick(bd::kSimTickMs);
    if (play.state(0) == 3) {
      swung = true;
    }
    if (play.order_of(0) == 0x12) {
      fight_order = true;
    }
  }
  CHECK(swung);
  CHECK(!fight_order);
  CHECK(play.order_of(0) == 0);
  CHECK(play.hp(32) <= 0);
  CHECK(play.hp(0) < 110);
  CHECK(play.hp(0) > 0);
  CHECK(play.state(0) != 3);

  // A unit already walking is not idle, so the same hit does not start a swing.
  synthetic::SynthUnit walker = Man(0, 3, 3, 0, 12, 50);
  bd::Playfield moving;
  moving.Reset(Mission(8, 12, {walker, Man(32, 4, 3, 1, 7, 80)}), tiles, timing);
  moving.SelectIds({0});
  CHECK(moving.Order(3, 9, false));
  CHECK(moving.state(0) == 1);
  Steps(moving, 60);
  CHECK(moving.hp(0) < 50);
  CHECK(moving.hp(32) == 80);
  CHECK(moving.state(0) != 3);
  CHECK(moving.order_of(0) == 0);
}

void TestReclickRestarts() {
  // combat.md 2.1. Melee stop frame is 3. A click before that is ignored.
  // A click after it restarts the swing at frame 0, so a second strike lands.
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  bd::Playfield once;
  once.Reset(Mission(8, 6, {Man(0, 3, 3, 0, 7, 110), Man(32, 4, 3, 1, 7, 80)}), tiles, timing, false);
  once.SelectIds({0});
  CHECK(once.Attack(32));
  Steps(once, 150);
  CHECK(once.hp(32) == 74);
  CHECK(once.hp(0) == 110);
  CHECK(once.order_of(32) == 0);
  CHECK(once.state(0) == 0);

  bd::Playfield play;
  play.Reset(Mission(8, 6, {Man(0, 3, 3, 0, 7, 110), Man(32, 4, 3, 1, 7, 80)}), tiles, timing, false);
  play.SelectIds({0});
  CHECK(play.Attack(32));
  int guard = 0;
  while (play.state(0) == 3 && play.frame_of(0) < 4 && guard < 80) {
    if (play.frame_of(0) >= 1 && play.frame_of(0) <= 2) {
      const int frame = play.frame_of(0);
      CHECK(!play.Attack(32));
      CHECK(play.frame_of(0) == frame);
    }
    play.Tick(bd::kSimTickMs);
    ++guard;
  }
  CHECK(play.hp(32) == 74);
  CHECK(play.state(0) == 3);
  CHECK(play.frame_of(0) >= 4);
  CHECK(play.Attack(32));
  CHECK(play.frame_of(0) == 0);
  CHECK(play.state(0) == 3);
  guard = 0;
  while (play.hp(32) == 74 && guard < 80) {
    play.Tick(bd::kSimTickMs);
    ++guard;
  }
  CHECK(play.hp(32) == 68);
  CHECK(guard < 80);
}

void TestShopOpen() {
  const bd::Tileset tiles = OpenTiles();
  struct Sink {
    static void On(void* user, bd::SfxId id, bool, int, int) {
      static_cast<std::vector<int>*>(user)->push_back(static_cast<int>(id));
    }
  };
  std::vector<int> ids;
  // units.md: type 17 in slots 128-131 is the ammo clerk. Entry 28 does not play.
  bd::Playfield clerk;
  clerk.Reset(Mission(8, 8, {Man(128, 4, 4, 4, 17, 100)}), tiles, bd::ShippedTiming(), false);
  clerk.SetSfx(&Sink::On, &ids);
  Select(clerk, 4, 4);
  CHECK(ids.empty());

  ids.clear();
  // Type 15 in slots 190-199 is the chemist. Entry 28 plays when the menu opens,
  // and a second click while it is already open is silent.
  bd::Playfield chemist;
  chemist.Reset(Mission(8, 8, {Man(190, 3, 3, 4, 15, 100)}), tiles, bd::ShippedTiming(), false);
  chemist.SetSfx(&Sink::On, &ids);
  Select(chemist, 3, 3);
  CHECK(ids.size() == 1);
  CHECK(ids[0] == static_cast<int>(bd::SfxId::ShopOpen));
  Select(chemist, 3, 3);
  CHECK(ids.size() == 1);

  ids.clear();
  bd::Playfield bystander;
  bystander.Reset(Mission(8, 8, {Man(136, 2, 2, 4, 10, 100)}), tiles, bd::ShippedTiming(), false);
  bystander.SetSfx(&Sink::On, &ids);
  Select(bystander, 2, 2);
  CHECK(ids.empty());
}

void TestDeterminism() {
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  auto run = [&]() {
    bd::Playfield play;
    play.SetSeed(bd::kSimSeed);
    play.Reset(Mission(8, 6, {Man(0, 2, 2, 0, 2, 180), Man(32, 3, 2, 1, 7, 30)}), tiles, timing);
    Select(play, 2, 2);
    play.Attack(32);
    Steps(play, 40);
    return std::to_string(play.hp(0)) + ":" + std::to_string(play.hp(32)) + ":" + std::to_string(play.state(32)) + ":" +
           std::to_string(play.seed());
  };
  CHECK(run() == run());
}

} // namespace

void TestDeathCue() {
  const bd::Tileset tiles = OpenTiles();
  bd::Playfield play;
  play.Reset(Mission(8, 8, {Man(0, 2, 2, 0, 0, 20)}), tiles, bd::ShippedTiming(), false);
  struct Sink {
    static void On(void* user, bd::SfxId id, bool, int, int) {
      static_cast<std::vector<int>*>(user)->push_back(static_cast<int>(id));
    }
  };
  std::vector<int> ids;
  play.SetSfx(&Sink::On, &ids);
  CHECK(play.DebugKill(0));
  play.Tick(bd::kSimTickMs);
  CHECK(ids.size() == 1);
  CHECK(ids[0] == static_cast<int>(bd::SfxId::DeathOther));
}

int TestFight() {
  TestWalkSpeed();
  TestMeleeKill();
  TestMolotov();
  TestAiEngages();
  TestEconomy();
  TestMeleeClosesDiagonal();
  TestChaseGivesUp();
  TestUnreachableRangedGivesUp();
  TestGroupAttack();
  TestDebugKill();
  TestDeathCue();
  TestMultiplayerStands();
  TestDefaultCamera();
  TestRecordHp();
  TestComputerFlag();
  TestSightAggro();
  TestSightWallBlocksAggro();
  TestIdleRetaliation();
  TestReclickRestarts();
  TestShopOpen();
  TestDeterminism();
  return g_failed;
}
