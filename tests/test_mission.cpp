#include "engine/campaign.hpp"

#include "synthetic.hpp"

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

bd::SlotSnap Living(int x, int y) {
  bd::SlotSnap slot;
  slot.seen = true;
  slot.state = 0;
  slot.hp = 10;
  slot.cell_x = x;
  slot.cell_y = y;
  return slot;
}

bd::Roster TwoGangs() {
  bd::Roster roster;
  roster.slots[0] = Living(1, 1);
  roster.slots[32] = Living(4, 2);
  return roster;
}

void TestProfileAndCampaign() {
  const std::string cfg = "[system]\r\n  Campaign = beatdown.cpg  \r\nDisplayFPS=0\r\n";
  CHECK(bd::ProfileString(cfg, "SYSTEM", "Campaign", "err", 63) == "beatdown.cpg");
  CHECK(bd::ProfileString(cfg, "SYSTEM", "DisplayFPS", "1", 63) == "0");
  CHECK(bd::ProfileString(cfg, "SYSTEM", "Missing", "err", 63) == "err");
  const std::string long_value(80, 'a');
  CHECK(bd::ProfileString("[S]\nk=" + long_value + "\n", "S", "k", "err", 63).size() == 63);

  const std::string cpg = "[CAMPAIGN]\r\nnumMission=99\r\nm1=maps/m1.map\r\nM2 = maps/m2.map\r\n";
  bd::Campaign campaign;
  campaign.loaded = true;
  campaign.text = cpg;
  CHECK(campaign.MapFor(1) == "maps/m1.map");
  CHECK(campaign.MapFor(2) == "maps/m2.map");
  CHECK(campaign.MapFor(3) == "err");
  CHECK(bd::ProfileString(cpg, "CAMPAIGN", "numMission", "err", 63) == "99");

  bd::Profile profile;
  profile.name = "BIG BOSS";
  profile.next = 1;
  profile.score = 0;
  profile = bd::ApplyMissionResult(profile, bd::MissionEnd::Win, 100);
  CHECK(profile.next == 2);
  CHECK(profile.score == 100);
  CHECK(campaign.MapFor(profile.next) == "maps/m2.map");
  profile = bd::ApplyMissionResult(profile, bd::MissionEnd::Lose, 50);
  CHECK(profile.next == 2);
  CHECK(profile.score == 100);

  const auto path = std::filesystem::temp_directory_path() / "beatdown-engine-progress" / "campaign.progress";
  std::filesystem::remove_all(path.parent_path());
  std::string error;
  CHECK(bd::SaveProgress(path.string(), profile, &error));
  CHECK(error.empty());
  const bd::Profile loaded = bd::LoadProgress(path.string(), &error);
  CHECK(error.empty());
  CHECK(loaded.saved);
  CHECK(loaded.name == "BIG BOSS");
  CHECK(loaded.next == 2);
  CHECK(loaded.score == 100);
  std::filesystem::remove_all(path.parent_path());

  const char* old_progress = std::getenv("BEATDOWN_PROGRESS");
  const char* old_xdg = std::getenv("XDG_DATA_HOME");
  setenv("BEATDOWN_PROGRESS", "/tmp/bd-progress", 1);
  CHECK(bd::ProgressPath() == "/tmp/bd-progress");
  unsetenv("BEATDOWN_PROGRESS");
  setenv("XDG_DATA_HOME", "/tmp/bd-xdg", 1);
  CHECK(bd::ProgressPath() == "/tmp/bd-xdg/beatdown/campaign.progress");
  if (old_progress) {
    setenv("BEATDOWN_PROGRESS", old_progress, 1);
  } else {
    unsetenv("BEATDOWN_PROGRESS");
  }
  if (old_xdg) {
    setenv("XDG_DATA_HOME", old_xdg, 1);
  } else {
    unsetenv("XDG_DATA_HOME");
  }
  CHECK(bd::IsMultiplayerMap("maps/mp1.map"));
  CHECK(bd::IsMultiplayerMap("maps/MPDTHBOWL.MAP"));
  CHECK(!bd::IsMultiplayerMap("maps/m1.map"));
}

void TestObjectives() {
  bd::MissionObjectives eliminate;
  eliminate.eliminate = true;
  eliminate.wipe[1] = 1;

  bd::Roster live = TwoGangs();
  bd::ObjectiveState none;
  const bd::ObjectiveState still =
      bd::EvaluateObjectives(eliminate, live, none, 0, bd::kMissionCheckMs);
  CHECK(still.end == bd::MissionEnd::Play);
  CHECK(still.tick == bd::kMissionCheckMs / 16);
  CHECK(!still.wipe_met);

  bd::Roster wiped = live;
  wiped.slots[32].hp = 0;
  wiped.slots[32].state = 0x17;
  const bd::ObjectiveState won = bd::EvaluateObjectives(eliminate, wiped, none, 3984, 4000);
  CHECK(won.end == bd::MissionEnd::Win);
  CHECK(won.tick == 250);
  CHECK(won.winner == 0);
  CHECK(won.wipe_met);

  bd::Roster empty_yellow;
  empty_yellow.slots[0] = Living(1, 1);
  const bd::ObjectiveState already = bd::EvaluateObjectives(eliminate, empty_yellow, none, 0, 4000);
  CHECK(already.end == bd::MissionEnd::Win);

  bd::Roster only_red = live;
  only_red.slots[0].hp = 0;
  only_red.slots[0].state = 0x17;
  const bd::ObjectiveState lost = bd::EvaluateObjectives(eliminate, only_red, none, 0, 4000);
  CHECK(lost.end == bd::MissionEnd::Lose);
  CHECK(lost.winner == -1);

  // m1-notes.md: both sides gone in one 4 s window is a win. The loss is overwritten.
  bd::Roster dead_player = wiped;
  dead_player.slots[0].hp = 0;
  dead_player.slots[0].state = 0x17;
  const bd::ObjectiveState mutual = bd::EvaluateObjectives(eliminate, dead_player, none, 0, 4000);
  CHECK(mutual.end == bd::MissionEnd::Win);
  CHECK(mutual.winner == 0);
  CHECK(mutual.wipe_met);

  const bd::ObjectiveState early = bd::EvaluateObjectives(eliminate, dead_player, none, 0, 16);
  CHECK(early.end == bd::MissionEnd::Play);

  bd::MissionObjectives kill;
  kill.kill_count = 1;
  kill.kill_slot[0] = 141;
  bd::Roster target;
  target.slots[0] = Living(1, 1);
  target.slots[141].seen = true;
  target.slots[141].hp = 0;
  target.slots[141].state = 0x16;
  CHECK(bd::EvaluateObjectives(kill, target, none, 0, 4000).end == bd::MissionEnd::Play);
  target.slots[141].state = 0x17;
  const bd::ObjectiveState killed = bd::EvaluateObjectives(kill, target, none, 0, 4000);
  CHECK(killed.end == bd::MissionEnd::Win);
  CHECK(killed.kills_dead == 1);

  bd::MissionObjectives protect;
  protect.protect = true;
  protect.protect_slot = 141;
  const bd::ObjectiveState failed = bd::EvaluateObjectives(protect, target, none, 0, 4000);
  CHECK(failed.end == bd::MissionEnd::Lose);
  CHECK(failed.winner == -1);
  CHECK(failed.protect_dead);

  bd::MissionObjectives reach;
  reach.reach_gang = 0;
  reach.reach_x = 3;
  reach.reach_y = 3;
  bd::Roster there;
  there.slots[0] = Living(3, 3);
  const bd::ObjectiveState reached = bd::EvaluateObjectives(reach, there, none, 0, 16);
  CHECK(reached.end == bd::MissionEnd::Win);
  CHECK(reached.tick == 1);
  CHECK(reached.reach_met);

  bd::MissionObjectives defend;
  defend.reach_gang = 1;
  defend.reach_x = 4;
  defend.reach_y = 2;
  const bd::ObjectiveState held = bd::EvaluateObjectives(defend, live, none, 0, 16);
  CHECK(held.end == bd::MissionEnd::Lose);
  CHECK(held.winner == 1);

  const std::string line = bd::FormatResult(won);
  CHECK(line == "result win tick=250");
  CHECK(bd::FormatResult(lost) == "result lose tick=250");
}

void TestMissionLoad() {
  synthetic::SynthMap spec;
  spec.w = 4;
  spec.h = 4;
  spec.play.assign(16, 0);
  spec.title = "LOAD";
  spec.briefing = "GO";
  spec.have_settings = true;
  spec.settings[0x00] = 1;
  spec.settings[0x03] = 1;
  spec.settings[0x06] = 1;
  spec.settings[0x08] = 141;
  spec.settings[0x24] = 7;
  synthetic::SynthUnit red;
  red.slot = 0;
  red.owner = 0;
  red.hp = 20;
  red.cash = 40;
  synthetic::SynthUnit yellow;
  yellow.slot = 32;
  yellow.owner = 1;
  yellow.hp = 20;
  yellow.cash = 15;
  spec.units = {red, yellow};
  const auto bytes = synthetic::MakeMap(spec);
  const auto map = bd::ParseMap(bytes.data(), bytes.size());
  CHECK(map.ok());
  const bd::MissionLoad load = bd::ReadMissionLoad(map.value);
  CHECK(load.objectives.eliminate);
  CHECK(load.objectives.wipe[1] == 1);
  CHECK(load.objectives.kill_count == 1);
  CHECK(load.objectives.kill_slot[0] == 141);
  CHECK(load.objectives.cd_track == 7);
  CHECK(load.gangs[0].members == 1);
  CHECK(load.gangs[0].cash == 40);
  CHECK(load.gangs[1].members == 1);
  CHECK(load.gangs[1].cash == 15);
  CHECK(load.gangs[2].members == 0);
  const std::string text = bd::FormatMissionLoad(load, "maps/m1.map");
  CHECK(text.find("triggers eliminate=1 kill=1 protect=0 reach=0") != std::string::npos);
  CHECK(text.find("cash red=40 yellow=15") != std::string::npos);
  CHECK(text.find("gangs red=1 yellow=1 blue=0 green=0") != std::string::npos);
}

} // namespace

int TestMission() {
  TestProfileAndCampaign();
  TestObjectives();
  TestMissionLoad();
  return g_failed;
}
