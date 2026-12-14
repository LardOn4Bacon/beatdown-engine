#pragma once

#include "engine/mapfile.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace bd {

// docs/formats/cfg.md and docs/formats/cpg.md.
// GetPrivateProfileStringA: section and key are case-insensitive, spaces
// around the value are trimmed, lines may end in CRLF. A missing key returns
// `fallback`. Values are kept to `max_chars` (the exe uses a 64-byte buffer).
std::string ProfileString(const std::string& text, const std::string& section, const std::string& key,
                          const std::string& fallback, int max_chars);

inline constexpr int kProfileChars = 63;
inline constexpr int kMissionCheckMs = 4000;
inline constexpr int kPlayerGang = 0;
inline constexpr char kCampaignMiss[] = "err";

// Block 11. docs/formats/map-objects.md. These four conditions are the
// mission triggers: nothing else in the specs is named a trigger.
struct MissionObjectives {
  bool eliminate = false;
  uint8_t wipe[4]{};
  int kill_count = 0;
  uint8_t kill_slot[2]{};
  bool protect = false;
  uint8_t protect_slot = 0;
  uint8_t reach_gang = 0;
  uint8_t reach_x = 0;
  uint8_t reach_y = 0;
  bool night = false;
  uint32_t cd_track = 0;
};

struct StartGang {
  int members = 0;
  int cash = 0;
};

struct MissionLoad {
  MissionObjectives objectives;
  StartGang gangs[4]{};
  int neutral = 0;
  int neutral_cash = 0;
};

MissionObjectives ReadObjectives(const std::array<uint8_t, kMapSettingsBytes>& settings);
MissionLoad ReadMissionLoad(const MissionMap& map);
std::string FormatMissionLoad(const MissionLoad& load, const std::string& path);

// One live slot for the win/lose check. `seen` stays true after the death fade.
struct SlotSnap {
  bool seen = false;
  int state = 0;
  int hp = 0;
  int cell_x = 0;
  int cell_y = 0;
};

struct Roster {
  std::array<SlotSnap, kMapUnits> slots{};

  // Used slots in that gang's 32-slot block with hp > 0 and state < 0x16.
  // A flagged gang with no such slot is already wiped out.
  int Alive(int gang) const;
};

enum class MissionEnd { Play, Win, Lose };

struct ObjectiveState {
  MissionEnd end = MissionEnd::Play;
  int tick = 0;
  int winner = -1;
  int gang_alive[4]{};
  bool wipe_met = false;
  int kills_dead = 0;
  bool protect_dead = false;
  bool reach_met = false;
};

// One fixed step. Most checks run when the clock crosses a 4000 ms boundary
// (not at t = 0). Reach runs on every step. map-objects.md, 0x4132c0.
// On that tick the loss test runs first. An eliminate win on the same tick
// overwrites it, so a mutual wipe is a win (docs/rules/m1-notes.md). Kill and
// protect are not reached when the player is already gone and eliminate did
// not win. Protect ends without setting the won flag. Reach runs after.
ObjectiveState EvaluateObjectives(const MissionObjectives& objectives, const Roster& roster, const ObjectiveState& prev,
                                  int64_t prev_ms, int64_t now_ms);

// docs/rules/skirmish-setup.md section 4 (0x4132c0) for an mp match.
// Reach is checked every update. Every 4000 ms, in order: own gang wiped is
// a loss; eliminate wins when the not-must-kill-or-dead count reaches 4
// (a mutual wipe overwrites the loss); kill and protect; then session
// player count below 2 is a win. `session_players` is 1 + computer opponents
// in the single-device deviation. Campaign uses EvaluateObjectives.
ObjectiveState EvaluateSkirmish(const MissionObjectives& objectives, const Roster& roster, const ObjectiveState& prev,
                                 int64_t prev_ms, int64_t now_ms, int session_players);

std::string FormatObjective(const MissionObjectives& objectives, const ObjectiveState& state);
std::string FormatResult(const ObjectiveState& state);

class MissionWatch {
 public:
  void Reset(const MissionMap& map, const std::string& path);
  // After Reset, when this watch is a skirmish. session_players < 2 wins
  // on the 4000 ms check (docs/rules/skirmish-setup.md section 4 step 5).
  void ArmSkirmish(int session_players);
  const std::string& load_log() const { return load_log_; }
  const MissionObjectives& objectives() const { return load_.objectives; }
  const ObjectiveState& state() const { return state_; }
  bool ended() const { return state_.end != MissionEnd::Play; }
  // Empty when nothing new is worth a line.
  std::string Step(const Roster& roster, int64_t prev_ms, int64_t now_ms);
  std::string FinalLine() const;

 private:
  MissionLoad load_{};
  ObjectiveState state_{};
  std::string load_log_;
  int64_t prev_ms_ = 0;
  bool stepped_ = false;
  bool skirmish_ = false;
  int session_players_ = 0;
};

// [SYSTEM] Campaign, default beatdown.cpg when the key is absent (cfg.md,
// "For an engine"). DisplayFPS is the engine overlay switch.
struct Campaign {
  std::string filename = "beatdown.cpg";
  std::string text;
  bool display_fps = true;
  bool loaded = false;

  // m<N>. A missing key is "err", which finishes the campaign. numMission is
  // not read.
  std::string MapFor(int mission) const;
};

Campaign LoadCampaign(const std::string& data_root, std::string* note);

// Confirmed profile fields (cpg.md): name, next mission, total score.
// The exe stores these in <game dir>/beatdown.pi. This engine never writes
// the game folder. The file under the XDG data dir is engine-owned.
// TODO(docs/formats/cpg.md): +0x5c is a guess and is not stored.
struct Profile {
  std::string name;
  uint16_t next = 1;
  uint32_t score = 0;
  bool saved = false;
};

// $BEATDOWN_PROGRESS, else $XDG_DATA_HOME/beatdown/campaign.progress,
// else $HOME/.local/share/beatdown/campaign.progress.
std::string ProgressPath();

bool SaveProgress(const std::string& path, const Profile& profile, std::string* error);
Profile LoadProgress(const std::string& path, std::string* error);

// Won: next += 1 and the mission score is added (economy.md, only on a win).
// Lost: the profile is unchanged, so the same mission is played again.
Profile ApplyMissionResult(Profile profile, MissionEnd end, int mission_score);

// mp*.map in maps/, including mpdthbowl.map. cpg.md.
bool IsMultiplayerMap(const std::string& relative_path);

} // namespace bd
