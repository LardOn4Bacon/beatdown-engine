#include "engine/campaign.hpp"
#include "engine/play.hpp"
#include "engine/shell.hpp"
#include "engine/skirmish.hpp"

#include "synthetic.hpp"

#include <cstdint>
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

bd::MissionMap Mission(int w, int h, std::vector<synthetic::SynthUnit> units) {
  synthetic::SynthMap spec;
  spec.w = static_cast<uint16_t>(w);
  spec.h = static_cast<uint16_t>(h);
  spec.play.assign(static_cast<size_t>(w * h), 0);
  spec.have_settings = true;
  spec.settings[0x00] = 1;
  spec.settings[0x02] = 1;
  spec.settings[0x03] = 1;
  spec.settings[0x04] = 1;
  spec.settings[0x05] = 1;
  spec.units = std::move(units);
  const auto bytes = synthetic::MakeMap(spec);
  return bd::ParseMap(bytes.data(), bytes.size()).value;
}

void Steps(bd::Playfield& play, int n) {
  for (int i = 0; i < n; ++i) {
    play.Tick(bd::kSimTickMs);
  }
}

uint64_t Hash(const std::string& text) {
  uint64_t hash = 14695981039346656037ull;
  for (unsigned char ch : text) {
    hash ^= ch;
    hash *= 1099511628211ull;
  }
  return hash;
}

std::string WatchUntil(bd::Playfield& play, bd::MissionWatch& watch, int ticks) {
  std::string last;
  int64_t prev = 0;
  for (int i = 0; i < ticks && !watch.ended(); ++i) {
    play.Tick(bd::kSimTickMs);
    const int64_t now = play.now();
    const std::string line = watch.Step(bd::RosterFromPlay(play), prev, now);
    if (!line.empty()) {
      last = line;
    }
    prev = now;
  }
  return last;
}

bd::MissionMap FourGangs() {
  synthetic::SynthUnit red = Man(0, 2, 2, 0, 9, 40);
  red.ammo = 3;
  red.cash = 4000;
  synthetic::SynthUnit yellow = Man(32, 5, 2, 1, 9, 80);
  yellow.ammo = 5;
  yellow.cash = 3700;
  synthetic::SynthUnit blue = Man(64, 8, 2, 2, 9, 10);
  blue.ammo = 1;
  blue.cash = 100;
  synthetic::SynthUnit green = Man(96, 10, 2, 3, 9, 10);
  green.ammo = 1;
  green.cash = 50;
  synthetic::SynthUnit neutral = Man(128, 2, 4, 4, 11, 20);
  neutral.cash = 15;
  synthetic::SynthUnit cop = Man(200, 4, 4, 4, 16, 30);
  return Mission(16, 8, {red, yellow, blue, green, neutral, cop});
}

void TestPrepareKeepsRecords() {
  bd::MissionMap map = FourGangs();
  const bd::SkirmishSetup setup = bd::PrepareSkirmishMap(map, 1);
  CHECK(setup.requested == 1);
  CHECK(setup.kept == 1);
  CHECK(setup.map_rivals == 3);
  CHECK(setup.session_players == 2);
  CHECK(setup.occupied[0]);
  CHECK(setup.occupied[1]);
  CHECK(!setup.occupied[2]);
  CHECK(!setup.occupied[3]);
  // docs/rules/skirmish-setup.md section 3: unoccupied gangs are state 0xFE.
  CHECK(map.units[64].state == 0xFE);
  CHECK(!map.units[64].used);
  CHECK(map.units[96].state == 0xFE);
  CHECK(!map.units[96].used);
  // Sections 2 and 3: neutrals (128-215) stay. Money, hp and ammo are the record.
  CHECK(map.units[0].used);
  CHECK(map.units[0].hp == 40);
  CHECK(map.units[0].ammo == 3);
  CHECK(map.units[0].cash == 4000);
  CHECK(map.units[32].hp == 80);
  CHECK(map.units[32].ammo == 5);
  CHECK(map.units[32].cash == 3700);
  CHECK(map.units[128].used);
  CHECK(map.units[128].hp == 20);
  CHECK(map.units[128].cash == 15);
  CHECK(map.units[200].used);
  // Section 4: must-kill is 0 for red, 1 for the kept rival, 0 for freed gangs.
  CHECK(map.settings[0x02] == 0);
  CHECK(map.settings[0x03] == 1);
  CHECK(map.settings[0x04] == 0);
  CHECK(map.settings[0x05] == 0);

  const bd::Tileset tiles = OpenTiles();
  bd::Playfield play;
  play.Reset(map, tiles, bd::ShippedTiming(), false);
  play.BeginSkirmish(setup, 1, bd::kSkirmishVarianceMed, false);
  CHECK(!play.computer_run(0));
  CHECK(play.computer_run(1));
  CHECK(!play.computer_run(2));
  CHECK(!play.computer_run(3));
  // Section 5: gang 4 is computer-run. Gangs 0-3 are not, except the deviation.
  CHECK(play.computer_run(4));
  CHECK(play.hp(0) == 40);
  CHECK(play.ammo(0) == 3);
  CHECK(play.cash(0) == 4000);
  CHECK(play.hp(32) == 80);
  CHECK(play.ammo(32) == 5);
  CHECK(play.cash(32) == 3700);
  CHECK(!play.slot_seen(64));
  CHECK(play.alive(0) == 1);
  CHECK(play.alive(1) == 1);
  CHECK(play.alive(2) == 0);
  CHECK(play.alive(3) == 0);
  CHECK(play.slot_seen(128));
  CHECK(play.note().find("skirmish seed=1") != std::string::npos);
  CHECK(play.note().find("kept=1") != std::string::npos);
  CHECK(play.note().find("session=2") != std::string::npos);
}

void TestDefaultKeepsEveryRival() {
  bd::MissionMap map = FourGangs();
  const bd::SkirmishSetup setup = bd::PrepareSkirmishMap(map, -1);
  CHECK(setup.requested == 3);
  CHECK(setup.kept == 3);
  CHECK(setup.session_players == 4);
  CHECK(map.units[32].used);
  CHECK(map.units[64].used);
  CHECK(map.units[96].used);
  CHECK(map.units[128].used);
  CHECK(map.settings[0x02] == 0);
  CHECK(map.settings[0x03] == 1);
  CHECK(map.settings[0x04] == 1);
  CHECK(map.settings[0x05] == 1);
}

void TestWinLoss() {
  const bd::Tileset tiles = OpenTiles();
  auto boot = [&](int opponents, bool kill_player, bool kill_rival) {
    bd::MissionMap map = FourGangs();
    const bd::SkirmishSetup setup = bd::PrepareSkirmishMap(map, opponents);
    bd::Playfield play;
    play.Reset(map, tiles, bd::ShippedTiming(), false);
    play.BeginSkirmish(setup, 1, bd::kSkirmishVarianceSteady, false);
    bd::MissionWatch watch;
    watch.Reset(map, "maps/mp.map");
    watch.ArmSkirmish(setup.session_players);
    if (kill_player) {
      CHECK(play.DebugKill(0));
    }
    if (kill_rival) {
      CHECK(play.DebugKill(32));
    }
    const std::string early = WatchUntil(play, watch, 100);
    CHECK(watch.state().end == bd::MissionEnd::Play);
    CHECK(early.find("result ") == std::string::npos);
    const std::string line = WatchUntil(play, watch, 200);
    return line;
  };
  const std::string loss = boot(1, true, false);
  CHECK(loss.find("result lose") != std::string::npos);
  const std::string win = boot(1, false, true);
  CHECK(win.find("result win") != std::string::npos);
  // Section 4: a mutual wipe in the same 4000 ms check is a win.
  const std::string mutual = boot(1, true, true);
  CHECK(mutual.find("result win") != std::string::npos);
  // --skirmish-opponents 0. The menu refuses 0. Session < 2 wins.
  const std::string solo = boot(0, false, false);
  CHECK(solo.find("result win") != std::string::npos);
}

void TestRulesDifferFromCampaign() {
  bd::MissionObjectives eliminate;
  eliminate.eliminate = true;
  bd::Roster red;
  bd::SlotSnap slot;
  slot.seen = true;
  slot.state = 0;
  slot.hp = 10;
  slot.cell_x = 1;
  slot.cell_y = 1;
  red.slots[0] = slot;
  bd::ObjectiveState none;
  // Campaign: an eliminate bit with no flags does not arm.
  const bd::ObjectiveState campaign = bd::EvaluateObjectives(eliminate, red, none, 0, 4000);
  CHECK(campaign.end == bd::MissionEnd::Play);
  // Skirmish section 4: not-must-kill counts toward 4, so this is a win.
  const bd::ObjectiveState skirmish = bd::EvaluateSkirmish(eliminate, red, none, 0, 4000, 2);
  CHECK(skirmish.end == bd::MissionEnd::Win);
  const bd::ObjectiveState early = bd::EvaluateSkirmish(eliminate, red, none, 0, 16, 1);
  CHECK(early.end == bd::MissionEnd::Play);
}

void TestNoAlliance() {
  // Red is out of the 350 px scan. Yellow's only legal target is blue.
  const bd::Tileset tiles = OpenTiles();
  bd::MissionMap map = Mission(24, 6, {Man(0, 1, 1, 0, 9, 80), Man(32, 16, 2, 1, 9, 80), Man(64, 17, 2, 2, 9, 80)});
  const bd::SkirmishSetup setup = bd::PrepareSkirmishMap(map, 2);
  CHECK(setup.kept == 2);
  bd::Playfield play;
  play.Reset(map, tiles, bd::ShippedTiming(), false);
  play.BeginSkirmish(setup, 1, bd::kSkirmishVarianceSteady, false);
  Steps(play, 4);
  CHECK(play.order_of(32) == 0x12);
  CHECK(play.hp(0) == 80);
}

void TestAiPlayerAndSeeds() {
  const bd::Tileset tiles = OpenTiles();
  auto run = [&](uint32_t seed, int ticks) {
    bd::MissionMap map = Mission(10, 8, {Man(0, 2, 2, 0, 7, 80), Man(1, 2, 3, 0, 7, 80), Man(32, 3, 2, 1, 7, 80)});
    const bd::SkirmishSetup setup = bd::PrepareSkirmishMap(map, 1);
    bd::Playfield play;
    play.Reset(map, tiles, bd::ShippedTiming(), false);
    play.BeginSkirmish(setup, seed, bd::kSkirmishVarianceWild, true);
    CHECK(play.computer_run(0));
    CHECK(play.skirmish_variance());
    Steps(play, ticks);
    return play.ai_log() + "|hp0=" + std::to_string(play.hp(0)) + " hp32=" + std::to_string(play.hp(32)) +
           " ord0=" + std::to_string(play.order_of(0)) + " ord32=" + std::to_string(play.order_of(32)) +
           " seed=" + std::to_string(play.seed()) + " note=" + play.note();
  };
  const std::string a = run(11, 40);
  const std::string b = run(11, 40);
  const std::string c = run(12, 40);
  CHECK(a == b);
  CHECK(Hash(a) == Hash(b));
  CHECK(a != c);
  CHECK(Hash(a) != Hash(c));
  const auto decisions = [](const std::string& text) {
    const auto cut = text.find("|hp0=");
    return cut == std::string::npos ? text : text.substr(0, cut);
  };
  CHECK(decisions(a) == decisions(b));
  CHECK(decisions(a) != decisions(c));
  CHECK(decisions(a).find("skirmish-ai personality") != std::string::npos);
  CHECK(a.find("skirmish seed=11") != std::string::npos);
  CHECK(c.find("skirmish seed=12") != std::string::npos);
}

void TestCampaignUntouched() {
  const bd::Tileset tiles = OpenTiles();
  const bd::UnitTiming timing = bd::ShippedTiming();
  auto run = [&]() {
    bd::Playfield play;
    play.SetSeed(bd::kSimSeed);
    play.Reset(Mission(8, 6, {Man(0, 2, 2, 0, 2, 180), Man(32, 3, 2, 1, 7, 30)}), tiles, timing);
    const bd::UnitPlace box = bd::PlaceUnit(2 * 33, 2 * 33, 96);
    play.Click(box.left + 42, box.top + 40, false);
    play.Attack(32);
    Steps(play, 40);
    CHECK(!play.skirmish_variance());
    CHECK(play.ai_log().empty());
    CHECK(!play.computer_run(0));
    CHECK(play.computer_run(1));
    CHECK(play.computer_run(4));
    return std::to_string(play.hp(0)) + ":" + std::to_string(play.hp(32)) + ":" + std::to_string(play.state(32)) + ":" +
           std::to_string(play.order_of(32)) + ":" + std::to_string(play.seed());
  };
  const std::string first = run();
  const std::string second = run();
  CHECK(first == second);
  CHECK(!first.empty());
}

} // namespace

int TestSkirmish() {
  TestPrepareKeepsRecords();
  TestDefaultKeepsEveryRival();
  TestWinLoss();
  TestRulesDifferFromCampaign();
  TestNoAlliance();
  TestAiPlayerAndSeeds();
  TestCampaignUntouched();
  return g_failed;
}
