#include "engine/campaign.hpp"
#include "engine/play.hpp"
#include "engine/skirmish.hpp"

#include "synthetic.hpp"

#include <cstdint>
#include <iostream>
#include <sstream>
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

bd::MissionMap SkirmishMap(int w, int h, std::vector<synthetic::SynthUnit> units) {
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

bd::MissionMap CampaignMap(int w, int h, std::vector<synthetic::SynthUnit> units) {
  synthetic::SynthMap spec;
  spec.w = static_cast<uint16_t>(w);
  spec.h = static_cast<uint16_t>(h);
  spec.play.assign(static_cast<size_t>(w * h), 0);
  spec.units = std::move(units);
  const auto bytes = synthetic::MakeMap(spec);
  return bd::ParseMap(bytes.data(), bytes.size()).value;
}

void Steps(bd::Playfield& play, int n) {
  for (int i = 0; i < n; ++i) {
    play.Tick(bd::kSimTickMs);
  }
}

bd::Roster Snap(const bd::Playfield& play) {
  bd::Roster roster;
  for (int i = 0; i < bd::kMapUnits; ++i) {
    bd::SlotSnap& slot = roster.slots[static_cast<size_t>(i)];
    slot.seen = play.slot_seen(i);
    slot.state = play.state(i);
    slot.hp = play.hp(i);
    slot.cell_x = play.cell_x(i);
    slot.cell_y = play.cell_y(i);
  }
  return roster;
}

struct Started {
  bd::Playfield play;
  bd::MissionWatch watch;
  bd::SkirmishSetup setup;
};

Started Start(const bd::MissionMap& map, const bd::Tileset& tiles, const bd::SkirmishRequest& request) {
  Started out;
  out.play.Reset(map, tiles, bd::ShippedTiming(), false);
  out.setup = bd::PlanSkirmish(map, request);
  out.play.BeginSkirmish(out.setup);
  out.watch.Reset(map, "maps/mp-test.map");
  out.watch.UseSkirmish(out.setup.sides, out.setup.must_kill, out.setup.rewrite_must_kill);
  return out;
}

void Advance(Started& match, int ticks) {
  for (int i = 0; i < ticks; ++i) {
    const int64_t before = match.play.now();
    match.play.Tick(bd::kSimTickMs);
    match.watch.Step(Snap(match.play), before, match.play.now());
  }
}

void TestRecordsAndSlots() {
  const bd::Tileset tiles = OpenTiles();
  synthetic::SynthUnit red = Man(0, 2, 2, 0, 9, 40);
  red.ammo = 7;
  red.cash = 4000;
  synthetic::SynthUnit edge = Man(31, 2, 3, 0, 9, 20);
  edge.ammo = 3;
  edge.cash = 10;
  synthetic::SynthUnit yellow = Man(32, 4, 2, 1, 9, 37);
  yellow.ammo = 9;
  yellow.cash = 3700;
  synthetic::SynthUnit yellow_end = Man(63, 4, 3, 1, 9, 11);
  yellow_end.cash = 5;
  synthetic::SynthUnit blue = Man(64, 6, 2, 2, 9, 50);
  blue.ammo = 1;
  blue.cash = 100;
  synthetic::SynthUnit green = Man(96, 6, 4, 3, 9, 50);
  green.ammo = 2;
  green.cash = 200;
  synthetic::SynthUnit neutral = Man(128, 2, 5, 4, 11, 30);
  neutral.cash = 15;
  const bd::MissionMap map = SkirmishMap(12, 8, {red, edge, yellow, yellow_end, blue, green, neutral});

  CHECK(bd::SkirmishGangMembers(map, 0) == 2);
  CHECK(bd::SkirmishGangMembers(map, 1) == 2);
  CHECK(bd::SkirmishGangMembers(map, 2) == 1);
  CHECK(bd::SkirmishGangMembers(map, 3) == 1);
  CHECK(bd::SkirmishOpponentSlots(map) == 3);

  bd::SkirmishRequest keep;
  keep.opponents = 1;
  keep.seed = 5;
  Started match = Start(map, tiles, keep);
  // Section 3: kept gangs keep the record. Slot 32 is gang 1, so it stays.
  CHECK(match.setup.deviation);
  CHECK(match.setup.opponents == 1);
  CHECK(match.setup.sides == 2);
  CHECK(match.setup.must_kill[0] == 0);
  CHECK(match.setup.must_kill[1] == 1);
  CHECK(match.setup.must_kill[2] == 0);
  CHECK(match.setup.must_kill[3] == 0);
  CHECK(match.play.hp(0) == 40);
  CHECK(match.play.ammo(0) == 7);
  CHECK(match.play.cash(0) == 4000);
  CHECK(match.play.hp(31) == 20);
  CHECK(match.play.hp(32) == 37);
  CHECK(match.play.ammo(32) == 9);
  CHECK(match.play.cash(32) == 3700);
  CHECK(match.play.cash(63) == 5);
  CHECK(match.play.computer_run(1));
  CHECK(!match.play.computer_run(0));
  CHECK(!match.play.computer_run(2));
  CHECK(!match.play.computer_run(3));
  // Section 5: gang 4 is computer-run. Its record is not freed.
  CHECK(match.play.computer_run(4));
  CHECK(match.play.hp(128) == 30);
  CHECK(match.play.cash(128) == 15);
  // Section 3: gangs 2 and 3 are freed (state 0xFE) and their counters are 0.
  CHECK(match.play.state(64) == 0xFE);
  CHECK(!match.play.slot_seen(64));
  CHECK(match.play.alive(2) == 0);
  CHECK(match.play.state(96) == 0xFE);
  CHECK(match.play.alive(3) == 0);
  CHECK(match.play.alive(0) == 2);
  CHECK(match.play.alive(1) == 2);
  CHECK(match.setup.log.find("hp=40") != std::string::npos);
  CHECK(match.setup.log.find("ammo=9") != std::string::npos);
  CHECK(match.setup.log.find("cash=3705") != std::string::npos);

  bd::SkirmishRequest all;
  all.opponents = -1;
  all.seed = 1;
  const bd::SkirmishSetup full = bd::PlanSkirmish(map, all);
  CHECK(full.opponents == 3);
  CHECK(full.sides == 4);
  CHECK(full.must_kill[1] == 1);
  CHECK(full.must_kill[2] == 1);
  CHECK(full.must_kill[3] == 1);
}

void TestWinLoss() {
  const bd::Tileset tiles = OpenTiles();
  synthetic::SynthUnit red = Man(0, 2, 2, 0, 9, 40);
  synthetic::SynthUnit yellow = Man(32, 5, 2, 1, 9, 40);
  const bd::MissionMap map = SkirmishMap(12, 6, {red, yellow});

  bd::SkirmishRequest req;
  req.opponents = 1;
  req.seed = 3;

  Started loss = Start(map, tiles, req);
  CHECK(loss.play.DebugKill(0));
  Advance(loss, 10);
  CHECK(loss.watch.state().end == bd::MissionEnd::Play);
  Advance(loss, 240);
  CHECK(loss.play.now() == 4000);
  CHECK(loss.watch.state().end == bd::MissionEnd::Lose);
  CHECK(loss.watch.state().winner == -1);

  Started win = Start(map, tiles, req);
  CHECK(win.play.DebugKill(32));
  Advance(win, 250);
  CHECK(win.watch.state().end == bd::MissionEnd::Win);
  CHECK(win.watch.state().winner == 0);

  // Section 4: loss is written first, then eliminate overwrites it. Mutual wipe is a win.
  Started mutual = Start(map, tiles, req);
  CHECK(mutual.play.DebugKill(0));
  CHECK(mutual.play.DebugKill(32));
  Advance(mutual, 250);
  CHECK(mutual.watch.state().end == bd::MissionEnd::Win);
  CHECK(mutual.watch.state().winner == 0);

  // opponents 0 follows section 3 and section 4 step 5. No second side, so the
  // first 4000 ms check wins without a kill.
  bd::SkirmishRequest spec;
  spec.opponents = 0;
  spec.seed = 9;
  Started empty = Start(map, tiles, spec);
  CHECK(!empty.setup.deviation);
  CHECK(empty.setup.sides == 1);
  CHECK(empty.setup.must_kill[0] == 0);
  CHECK(empty.setup.must_kill[1] == 0);
  CHECK(empty.play.state(32) == 0xFE);
  CHECK(empty.play.alive(1) == 0);
  CHECK(!empty.play.computer_run(1));
  CHECK(empty.play.computer_run(4));
  CHECK(empty.play.hp(0) == 40);
  CHECK(empty.play.skirmish_decisions().empty());
  Advance(empty, 249);
  CHECK(empty.watch.state().end == bd::MissionEnd::Play);
  Advance(empty, 1);
  CHECK(empty.watch.state().end == bd::MissionEnd::Win);
}

void TestSeedAndCampaign() {
  const bd::Tileset tiles = OpenTiles();
  synthetic::SynthUnit red = Man(0, 2, 2, 0, 9, 80);
  synthetic::SynthUnit red2 = Man(1, 2, 3, 0, 9, 80);
  synthetic::SynthUnit yellow = Man(32, 3, 2, 1, 9, 80);
  yellow.wp_count = 2;
  yellow.waits[0] = 200;
  yellow.waits[1] = 200;
  yellow.waypoints[0] = 2 * 200 + 8;
  yellow.waypoints[1] = 2 * 200 + 6;
  const bd::MissionMap map = SkirmishMap(16, 8, {red, red2, yellow});

  auto run = [&](uint32_t seed) {
    bd::SkirmishRequest req;
    req.opponents = 1;
    req.predict = static_cast<int>(bd::SkirmishPredict::Wild);
    req.ai_player = true;
    req.seed = seed;
    Started match = Start(map, tiles, req);
    Advance(match, 80);
    return match.play.skirmish_log();
  };
  const std::string one = run(1);
  const std::string again = run(1);
  const std::string two = run(2);
  CHECK(one == again);
  CHECK(one != two);
  CHECK(one.find("skirmish-ai") != std::string::npos);
  CHECK(two.find("decide=") != std::string::npos);
  CHECK(one.find("roll=") != two.find("roll=") || one != two);

  // Campaign path: rival AI, no skirmish arm. Decisions stay empty and two
  // runs match, including the idle-pause seed.
  auto campaign = [&]() {
    bd::Playfield play;
    play.Reset(CampaignMap(16, 6, {Man(0, 2, 2, 0, 7, 110), Man(32, 12, 2, 1, 9, 70)}), tiles, bd::ShippedTiming());
    Steps(play, 4);
    return std::to_string(play.order_of(32)) + ":" + std::to_string(play.ammo(32)) + ":" +
           std::to_string(play.cell_x(32)) + ":" + std::to_string(play.seed()) + ":" + play.skirmish_decisions();
  };
  const std::string left = campaign();
  const std::string right = campaign();
  CHECK(left == right);
  CHECK(left.find(":20:") != std::string::npos);
  CHECK(left.find("skirmish-ai") == std::string::npos);

  bd::Playfield plain;
  plain.Reset(CampaignMap(8, 6, {Man(0, 2, 2, 0, 9, 40), Man(32, 4, 2, 1, 9, 40)}), tiles, bd::ShippedTiming());
  CHECK(!plain.computer_run(0));
  CHECK(plain.computer_run(1));
  CHECK(plain.computer_run(4));
  CHECK(!plain.skirmish_active());
  CHECK(plain.seed() == 1);
}

uint64_t Fnv(const std::string& text) {
  uint64_t hash = 14695981039346656037ull;
  for (unsigned char ch : text) {
    hash ^= ch;
    hash *= 1099511628211ull;
  }
  return hash;
}

// Campaign sim fingerprint. A far rival with no route must stay put: the 350 px
// scan does not seek. Pinned so a skirmish-only change cannot move this hash.
void TestCampaignPin() {
  const bd::Tileset tiles = OpenTiles();
  synthetic::SynthUnit player = Man(0, 2, 2, 0, 9, 90);
  synthetic::SynthUnit close = Man(32, 4, 2, 1, 9, 40);
  synthetic::SynthUnit routed = Man(33, 22, 2, 1, 9, 70);
  routed.wp_count = 2;
  routed.waits[0] = 0;
  routed.waits[1] = 100;
  routed.waypoints[0] = 2 * 200 + 26;
  routed.waypoints[1] = 2 * 200 + 22;
  synthetic::SynthUnit far = Man(34, 22, 6, 1, 9, 70);
  synthetic::SynthUnit other = Man(64, 40, 4, 2, 9, 55);
  bd::Playfield play;
  play.Reset(CampaignMap(48, 10, {player, close, routed, far, other}), tiles, bd::ShippedTiming());
  CHECK(!play.skirmish_active());
  CHECK(play.computer_run(1));
  CHECK(!play.computer_run(0));
  const int far_x = play.cell_x(34);
  const int far_y = play.cell_y(34);
  const int other_x = play.cell_x(64);
  const int other_y = play.cell_y(64);
  Steps(play, 240);
  CHECK(play.cell_x(34) == far_x);
  CHECK(play.cell_y(34) == far_y);
  CHECK(play.cell_x(64) == other_x);
  CHECK(play.cell_y(64) == other_y);
  CHECK(play.order_of(32) == 0x12);
  CHECK(play.skirmish_decisions().empty());
  CHECK(play.seed() != 0);
  std::ostringstream text;
  text << play.seed() << '\n';
  for (int slot : {0, 32, 33, 34, 64}) {
    text << slot << ' ' << play.cell_x(slot) << ' ' << play.cell_y(slot) << ' ' << play.hp(slot) << ' '
         << play.state(slot) << ' ' << play.order_of(slot) << ' ' << play.ammo(slot) << '\n';
  }
  // Captured before the skirmish seek existed. A campaign tick must not move it.
  CHECK(Fnv(text.str()) == 897861136810433432ull);
}

bd::MissionMap FarMap() {
  // 17 cells * 33 px = 561, past the 350 px scan and past 500 px.
  return SkirmishMap(58, 8,
                     {Man(0, 2, 3, 0, 9, 12), Man(32, 19, 3, 1, 9, 12), Man(64, 36, 3, 2, 9, 12),
                      Man(96, 53, 3, 3, 9, 12)});
}

struct SeekRun {
  bd::MissionEnd end = bd::MissionEnd::Play;
  int tick = 0;
  std::string log;
  int cell[4]{};
  int hp[4]{};
};

SeekRun PlayFar(const bd::Tileset& tiles, const bd::MissionMap& map, uint32_t seed, int predict, int budget,
                int difficulty = static_cast<int>(bd::SkirmishDifficulty::Hard)) {
  bd::SkirmishRequest req;
  req.opponents = 3;
  req.predict = predict;
  req.difficulty = difficulty;
  req.ai_player = true;
  req.seed = seed;
  Started match = Start(map, tiles, req);
  int ticks = 0;
  while (ticks < budget && match.watch.state().end == bd::MissionEnd::Play) {
    Advance(match, 1);
    ++ticks;
  }
  SeekRun out;
  out.end = match.watch.state().end;
  out.tick = match.watch.state().tick;
  out.log = match.play.skirmish_log();
  const int slots[4] = {0, 32, 64, 96};
  for (int i = 0; i < 4; ++i) {
    out.cell[i] = match.play.cell_x(slots[i]);
    out.hp[i] = match.play.hp(slots[i]);
  }
  return out;
}

void TestSeek() {
  const bd::Tileset tiles = OpenTiles();
  const bd::MissionMap map = FarMap();
  const int gap = (19 - 2) * 33;
  CHECK(gap > 500);
  CHECK(gap > 350);

  // Same geometry, campaign rules: no variance, no seek, nobody walks.
  bd::Playfield camp;
  camp.Reset(map, tiles, bd::ShippedTiming());
  CHECK(!camp.skirmish_active());
  CHECK(!camp.computer_run(0));
  CHECK(camp.computer_run(1));
  Steps(camp, 200);
  CHECK(camp.cell_x(0) == 2);
  CHECK(camp.cell_x(32) == 19);
  CHECK(camp.cell_x(64) == 36);
  CHECK(camp.cell_x(96) == 53);
  CHECK(camp.skirmish_decisions().empty());

  bd::SkirmishRequest steady;
  steady.opponents = 3;
  steady.predict = static_cast<int>(bd::SkirmishPredict::Steady);
  steady.difficulty = static_cast<int>(bd::SkirmishDifficulty::Hard);
  steady.ai_player = true;
  steady.seed = 1;
  Started hold = Start(map, tiles, steady);
  CHECK(hold.setup.opponents == 3);
  CHECK(hold.play.computer_run(0));
  CHECK(hold.play.computer_run(1));
  CHECK(hold.play.computer_run(2));
  CHECK(hold.play.computer_run(3));
  const int start_x[4] = {2, 19, 36, 53};
  const int slots[4] = {0, 32, 64, 96};
  // Defensive gangs are still on their start cell. Aggressive ones may already be walking.
  Advance(hold, 30);
  for (int gang = 0; gang < 4; ++gang) {
    if (hold.setup.personality[gang] < 50) {
      CHECK(hold.play.cell_x(slots[gang]) == start_x[gang]);
      CHECK(hold.play.cell_y(slots[gang]) == 3);
    }
  }
  CHECK(hold.play.skirmish_decisions().find("decide=seek-hold") != std::string::npos);
  CHECK(hold.play.skirmish_decisions().find("decide=seek-regroup-check") == std::string::npos);
  CHECK(hold.play.skirmish_decisions().find("decide=seek-repick-check") == std::string::npos);

  const uint32_t seeds[] = {1, 2, 5, 11, 42};
  const int predicts[] = {static_cast<int>(bd::SkirmishPredict::Steady), static_cast<int>(bd::SkirmishPredict::Mixed),
                          static_cast<int>(bd::SkirmishPredict::Wild)};
  SeekRun again;
  bool have_again = false;
  for (uint32_t seed : seeds) {
    for (int predict : predicts) {
      const SeekRun run = PlayFar(tiles, map, seed, predict, 8000);
      if (run.end == bd::MissionEnd::Play) {
        std::cerr << "seek did not end seed=" << seed << " predict=" << predict << " tick=" << run.tick << "\n"
                  << run.log << '\n';
      }
      CHECK(run.end == bd::MissionEnd::Win || run.end == bd::MissionEnd::Lose);
      CHECK(run.log.find("decide=seek") != std::string::npos);
      CHECK(run.tick > 0);
      CHECK(run.tick <= 8000);
      if (seed == 11 && predict == static_cast<int>(bd::SkirmishPredict::Wild)) {
        again = PlayFar(tiles, map, seed, predict, 8000);
        have_again = true;
        CHECK(again.end == run.end);
        CHECK(again.tick == run.tick);
        CHECK(again.log == run.log);
        for (int i = 0; i < 4; ++i) {
          CHECK(again.cell[i] == run.cell[i]);
          CHECK(again.hp[i] == run.hp[i]);
        }
      }
    }
  }
  CHECK(have_again);
  const SeekRun other = PlayFar(tiles, map, 12, static_cast<int>(bd::SkirmishPredict::Wild), 8000);
  CHECK(other.log != again.log);

  // Two members so wild can regroup. Steady never rolls that check.
  const bd::MissionMap pair =
      SkirmishMap(40, 8, {Man(0, 2, 2, 0, 9, 40), Man(1, 3, 2, 0, 9, 40), Man(32, 22, 2, 1, 9, 40), Man(33, 23, 2, 1, 9, 40)});
  auto variance_of = [&](int predict) {
    bd::SkirmishRequest req;
    req.opponents = 1;
    req.predict = predict;
    req.difficulty = static_cast<int>(bd::SkirmishDifficulty::Hard);
    req.ai_player = true;
    req.seed = 7;
    Started match = Start(pair, tiles, req);
    Advance(match, 900);
    return match.play.skirmish_decisions();
  };
  const std::string steady_log = variance_of(static_cast<int>(bd::SkirmishPredict::Steady));
  const std::string wild_log = variance_of(static_cast<int>(bd::SkirmishPredict::Wild));
  CHECK(steady_log.find("decide=seek-regroup-check") == std::string::npos);
  CHECK(steady_log.find("decide=seek-idle") == std::string::npos);
  CHECK(wild_log.find("decide=seek-regroup-check") != std::string::npos);
  CHECK(wild_log.find("decide=seek-idle") != std::string::npos);
}

void TestDifficulty() {
  const bd::Tileset tiles = OpenTiles();
  const bd::MissionMap map = FarMap();
  const int hard = static_cast<int>(bd::SkirmishDifficulty::Hard);
  const int normal = static_cast<int>(bd::SkirmishDifficulty::Normal);
  const int easy = static_cast<int>(bd::SkirmishDifficulty::Easy);
  const int predict = static_cast<int>(bd::SkirmishPredict::Mixed);
  auto once = [&](int difficulty) { return PlayFar(tiles, map, 11, predict, 16000, difficulty); };
  const SeekRun hard_a = once(hard);
  const SeekRun hard_b = once(hard);
  const SeekRun normal_run = once(normal);
  const SeekRun easy_run = once(easy);
  CHECK(hard_a.end == bd::MissionEnd::Win || hard_a.end == bd::MissionEnd::Lose);
  CHECK(normal_run.end == bd::MissionEnd::Win || normal_run.end == bd::MissionEnd::Lose);
  CHECK(easy_run.end == bd::MissionEnd::Win || easy_run.end == bd::MissionEnd::Lose);
  CHECK(hard_a.tick == hard_b.tick);
  CHECK(hard_a.log == hard_b.log);
  CHECK(hard_a.tick < normal_run.tick);
  CHECK(normal_run.tick < easy_run.tick);
  CHECK(hard_a.log.find("decide=grace") == std::string::npos);
  CHECK(hard_a.log.find("decide=seek-home") == std::string::npos);
  CHECK(hard_a.log.find("decide=assist") == std::string::npos);
  CHECK(normal_run.log.find("decide=grace") != std::string::npos);
  CHECK(normal_run.log.find("difficulty=NORMAL") != std::string::npos);
  CHECK(easy_run.log.find("difficulty=EASY") != std::string::npos);
  CHECK(hard_a.log.find("difficulty=HARD") != std::string::npos);
}

bd::MissionMap PackMap() {
  std::vector<synthetic::SynthUnit> units;
  const int origin[4][2] = {{2, 3}, {22, 3}, {42, 3}, {22, 20}};
  for (int gang = 0; gang < 4; ++gang) {
    for (int i = 0; i < 4; ++i) {
      units.push_back(Man(gang * 32 + i, origin[gang][0] + (i % 2), origin[gang][1] + (i / 2), gang, 9, 12));
    }
  }
  return SkirmishMap(64, 24, std::move(units));
}

void TestLateFinish() {
  // Player gang stands. Four members each. Outnumbered survivors used to
  // regroup until the tick budget ran out. The finish clock ends the match.
  const bd::Tileset tiles = OpenTiles();
  const bd::MissionMap map = PackMap();
  const int diffs[] = {static_cast<int>(bd::SkirmishDifficulty::Hard), static_cast<int>(bd::SkirmishDifficulty::Normal),
                       static_cast<int>(bd::SkirmishDifficulty::Easy)};
  const uint32_t seeds[] = {1, 2, 4, 6};
  for (int difficulty : diffs) {
    for (uint32_t seed : seeds) {
      bd::SkirmishRequest req;
      req.opponents = 3;
      req.predict = static_cast<int>(bd::SkirmishPredict::Mixed);
      req.difficulty = difficulty;
      req.seed = seed;
      Started match = Start(map, tiles, req);
      int ticks = 0;
      const int budget = 12000;
      while (ticks < budget && match.watch.state().end == bd::MissionEnd::Play) {
        Advance(match, 1);
        ++ticks;
      }
      if (match.watch.state().end == bd::MissionEnd::Play) {
        std::cerr << "late finish stalled difficulty=" << difficulty << " seed=" << seed << " tick=" << ticks
                  << " alive " << match.play.alive(0) << " " << match.play.alive(1) << " " << match.play.alive(2) << " "
                  << match.play.alive(3) << "\n";
      }
      CHECK(match.watch.state().end == bd::MissionEnd::Win || match.watch.state().end == bd::MissionEnd::Lose);
      CHECK(ticks > 0);
      CHECK(ticks <= budget);
    }
  }
}

} // namespace

int TestSkirmish() {
  TestRecordsAndSlots();
  TestWinLoss();
  TestSeedAndCampaign();
  TestCampaignPin();
  TestSeek();
  TestDifficulty();
  TestLateFinish();
  return g_failed;
}
