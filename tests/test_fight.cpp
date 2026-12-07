#include "engine/play.hpp"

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
  CHECK(play.computer_gangs() == 3);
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

int TestFight() {
  TestWalkSpeed();
  TestMeleeKill();
  TestMolotov();
  TestAiEngages();
  TestEconomy();
  TestDeterminism();
  return g_failed;
}
