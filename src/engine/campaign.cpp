#include "engine/campaign.hpp"

#include "engine/datadir.hpp"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bd {
namespace {

std::string Trim(std::string text) {
  size_t begin = 0;
  while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) {
    ++begin;
  }
  size_t end = text.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
    --end;
  }
  return text.substr(begin, end - begin);
}

bool SameKey(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

std::string Clip(std::string text, int max_chars) {
  if (max_chars < 0) {
    max_chars = 0;
  }
  if (static_cast<int>(text.size()) > max_chars) {
    text.resize(static_cast<size_t>(max_chars));
  }
  return text;
}

bool DeadState(const SlotSnap& slot) {
  return slot.seen && (slot.hp <= 0 || slot.state >= 0x16);
}

bool Living(const SlotSnap& slot) {
  return slot.seen && slot.hp > 0 && slot.state < 0x16;
}

std::string EndName(MissionEnd end) {
  if (end == MissionEnd::Win) {
    return "win";
  }
  if (end == MissionEnd::Lose) {
    return "lose";
  }
  return "play";
}

bool ParseU32(const std::string& text, uint32_t& out) {
  if (text.empty()) {
    return false;
  }
  uint32_t value = 0;
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto parsed = std::from_chars(begin, end, value);
  if (parsed.ec != std::errc() || parsed.ptr != end) {
    return false;
  }
  out = value;
  return true;
}

std::string ReadTextFile(const std::string& path, std::string* error) {
  std::ifstream in(path);
  if (!in) {
    if (error) {
      *error = "cannot read " + path;
    }
    return {};
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

} // namespace

std::string ProfileString(const std::string& text, const std::string& section, const std::string& key,
                          const std::string& fallback, int max_chars) {
  std::string current;
  bool in = false;
  size_t at = 0;
  while (at <= text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string line = text.substr(at, end - at);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    at = end + 1;
    line = Trim(line);
    if (line.empty() || line.front() == ';') {
      if (end == text.size()) {
        break;
      }
      continue;
    }
    if (line.front() == '[' && line.back() == ']') {
      current = Trim(line.substr(1, line.size() - 2));
      in = SameKey(current, section);
      if (end == text.size()) {
        break;
      }
      continue;
    }
    if (in) {
      const size_t eq = line.find('=');
      if (eq != std::string::npos) {
        const std::string found = Trim(line.substr(0, eq));
        if (SameKey(found, key)) {
          return Clip(Trim(line.substr(eq + 1)), max_chars);
        }
      }
    }
    if (end == text.size()) {
      break;
    }
  }
  return Clip(fallback, max_chars);
}

int Roster::Alive(int gang) const {
  if (gang < 0 || gang > 3) {
    return 0;
  }
  int count = 0;
  const int begin = gang * 32;
  for (int i = begin; i < begin + 32; ++i) {
    if (Living(slots[static_cast<size_t>(i)])) {
      ++count;
    }
  }
  return count;
}

MissionObjectives ReadObjectives(const std::array<uint8_t, kMapSettingsBytes>& settings) {
  MissionObjectives out;
  out.eliminate = settings[0x00] == 1;
  for (int i = 0; i < 4; ++i) {
    out.wipe[i] = settings[static_cast<size_t>(0x02 + i)] == 1 ? 1 : 0;
  }
  out.kill_count = settings[0x06];
  out.kill_slot[0] = settings[0x08];
  out.kill_slot[1] = settings[0x09];
  out.protect = settings[0x10] == 1;
  out.protect_slot = settings[0x12];
  out.reach_gang = settings[0x1a];
  out.reach_x = settings[0x1b];
  out.reach_y = settings[0x1c];
  out.night = settings[0x20] != 0;
  out.cd_track = static_cast<uint32_t>(settings[0x24]) | (static_cast<uint32_t>(settings[0x25]) << 8) |
                 (static_cast<uint32_t>(settings[0x26]) << 16) | (static_cast<uint32_t>(settings[0x27]) << 24);
  return out;
}

MissionLoad ReadMissionLoad(const MissionMap& map) {
  MissionLoad load;
  load.objectives = ReadObjectives(map.settings);
  const int slots = static_cast<int>(map.units.size());
  for (int i = 0; i < slots && i < kMapUnits; ++i) {
    const MapUnit& unit = map.units[static_cast<size_t>(i)];
    if (!unit.used) {
      continue;
    }
    if (i < 128) {
      StartGang& gang = load.gangs[i / 32];
      gang.members += 1;
      gang.cash += unit.cash;
    } else {
      load.neutral += 1;
      load.neutral_cash += unit.cash;
    }
  }
  return load;
}

std::string FormatMissionLoad(const MissionLoad& load, const std::string& path) {
  const MissionObjectives& obj = load.objectives;
  std::ostringstream out;
  out << "mission " << path << "\n";
  out << "objectives eliminate=" << (obj.eliminate ? 1 : 0) << " wipe=" << static_cast<int>(obj.wipe[0])
      << static_cast<int>(obj.wipe[1]) << static_cast<int>(obj.wipe[2]) << static_cast<int>(obj.wipe[3])
      << " kill=" << obj.kill_count << " slots=" << static_cast<int>(obj.kill_slot[0]) << ","
      << static_cast<int>(obj.kill_slot[1]) << " protect=" << (obj.protect ? 1 : 0)
      << " slot=" << static_cast<int>(obj.protect_slot) << " reach_gang=" << static_cast<int>(obj.reach_gang)
      << " cell=" << static_cast<int>(obj.reach_x) << "," << static_cast<int>(obj.reach_y)
      << " night=" << (obj.night ? 1 : 0) << " track=" << obj.cd_track << "\n";
  out << "gangs red=" << load.gangs[0].members << " yellow=" << load.gangs[1].members
      << " blue=" << load.gangs[2].members << " green=" << load.gangs[3].members << " neutral=" << load.neutral
      << "\n";
  out << "cash red=" << load.gangs[0].cash << " yellow=" << load.gangs[1].cash << " blue=" << load.gangs[2].cash
      << " green=" << load.gangs[3].cash << " neutral=" << load.neutral_cash << "\n";
  const int reach = obj.reach_x != 0 ? 1 : 0;
  const int kill = (obj.kill_count == 1 || obj.kill_count == 2) ? obj.kill_count : 0;
  out << "triggers eliminate=" << (obj.eliminate ? 1 : 0) << " kill=" << kill << " protect=" << (obj.protect ? 1 : 0)
      << " reach=" << reach;
  return out.str();
}

ObjectiveState EvaluateObjectives(const MissionObjectives& objectives, const Roster& roster, const ObjectiveState& prev,
                                  int64_t prev_ms, int64_t now_ms) {
  if (prev.end != MissionEnd::Play) {
    return prev;
  }
  if (now_ms < prev_ms) {
    return prev;
  }
  ObjectiveState state = prev;
  state.tick = static_cast<int>(now_ms / 16);
  for (int gang = 0; gang < 4; ++gang) {
    state.gang_alive[gang] = roster.Alive(gang);
  }
  const bool periodic = prev_ms / kMissionCheckMs != now_ms / kMissionCheckMs;
  if (periodic) {
    // m1-notes.md: loss is recorded first. A wipe on this same tick overwrites it.
    if (state.gang_alive[kPlayerGang] == 0) {
      state.end = MissionEnd::Lose;
      state.winner = -1;
    }
    state.wipe_met = false;
    if (objectives.eliminate) {
      int flagged = 0;
      state.wipe_met = true;
      for (int gang = 0; gang < 4; ++gang) {
        if (objectives.wipe[gang] == 0) {
          continue;
        }
        ++flagged;
        if (state.gang_alive[gang] > 0) {
          state.wipe_met = false;
        }
      }
      // "Every gang flagged below" needs a flagged gang. An eliminate bit
      // with no flags does not arm the trigger.
      if (flagged == 0) {
        state.wipe_met = false;
      }
      if (state.wipe_met) {
        // Overwrites a loss recorded above. A mutual wipe in this window is a win.
        state.winner = kPlayerGang;
        state.end = MissionEnd::Win;
      }
    }
    if (state.end == MissionEnd::Lose) {
      return state;
    }
    state.kills_dead = 0;
    if (objectives.kill_count == 1 || objectives.kill_count == 2) {
      for (int i = 0; i < objectives.kill_count; ++i) {
        const int slot = objectives.kill_slot[i];
        if (slot >= 0 && slot < kMapUnits) {
          const SlotSnap& unit = roster.slots[static_cast<size_t>(slot)];
          if (unit.seen && unit.state > 0x16) {
            ++state.kills_dead;
          }
        }
      }
      if (state.kills_dead >= objectives.kill_count) {
        state.winner = kPlayerGang;
      }
    }
    state.protect_dead = false;
    if (objectives.protect && objectives.protect_slot < kMapUnits) {
      state.protect_dead = DeadState(roster.slots[objectives.protect_slot]);
    }
    if (state.winner == kPlayerGang) {
      state.end = MissionEnd::Win;
      return state;
    }
    if (state.protect_dead) {
      state.end = MissionEnd::Lose;
      state.winner = -1;
      return state;
    }
  }
  if (objectives.reach_x != 0 && objectives.reach_gang < 4) {
    const int gang = objectives.reach_gang;
    const int begin = gang * 32;
    for (int i = begin; i < begin + 32; ++i) {
      const SlotSnap& unit = roster.slots[static_cast<size_t>(i)];
      if (!Living(unit)) {
        continue;
      }
      if (unit.cell_x == objectives.reach_x && unit.cell_y == objectives.reach_y) {
        state.reach_met = true;
        state.winner = gang;
        state.end = gang == kPlayerGang ? MissionEnd::Win : MissionEnd::Lose;
        return state;
      }
    }
  }
  return state;
}

ObjectiveState EvaluateSkirmish(const MissionObjectives& objectives, const Roster& roster, const ObjectiveState& prev,
                                 int64_t prev_ms, int64_t now_ms, int session_players) {
  if (prev.end != MissionEnd::Play) {
    return prev;
  }
  if (now_ms < prev_ms) {
    return prev;
  }
  ObjectiveState state = prev;
  state.tick = static_cast<int>(now_ms / 16);
  for (int gang = 0; gang < 4; ++gang) {
    state.gang_alive[gang] = roster.Alive(gang);
  }
  // docs/rules/skirmish-setup.md section 4 step 1. Reach is every update.
  // Shipped mp maps leave the reach cell at 0, so this does not end them.
  if (objectives.reach_x != 0 && objectives.reach_gang < 4) {
    const int gang = objectives.reach_gang;
    const int begin = gang * 32;
    for (int i = begin; i < begin + 32; ++i) {
      const SlotSnap& unit = roster.slots[static_cast<size_t>(i)];
      if (!Living(unit)) {
        continue;
      }
      if (unit.cell_x == objectives.reach_x && unit.cell_y == objectives.reach_y) {
        state.reach_met = true;
        state.winner = gang;
        state.end = gang == kPlayerGang ? MissionEnd::Win : MissionEnd::Lose;
        return state;
      }
    }
  }
  const bool periodic = prev_ms / kMissionCheckMs != now_ms / kMissionCheckMs;
  if (!periodic) {
    return state;
  }
  // Step 2. Own gang wiped is a loss. Checked before eliminate.
  if (state.gang_alive[kPlayerGang] == 0) {
    state.end = MissionEnd::Lose;
    state.winner = -1;
  }
  // Step 3. Count gangs that are not must-kill or have no one alive.
  // Reaching 4 wins, and overwrites a loss from this same check.
  state.wipe_met = false;
  if (objectives.eliminate) {
    int count = 0;
    for (int gang = 0; gang < 4; ++gang) {
      if (objectives.wipe[gang] == 0 || state.gang_alive[gang] == 0) {
        ++count;
      }
    }
    state.wipe_met = count >= 4;
    if (state.wipe_met) {
      state.winner = kPlayerGang;
      state.end = MissionEnd::Win;
    }
  }
  // Step 4. Kill-target and protect. Not used by shipped mp maps (all zero).
  if (state.end == MissionEnd::Play) {
    state.kills_dead = 0;
    if (objectives.kill_count == 1 || objectives.kill_count == 2) {
      for (int i = 0; i < objectives.kill_count; ++i) {
        const int slot = objectives.kill_slot[i];
        if (slot >= 0 && slot < kMapUnits) {
          const SlotSnap& unit = roster.slots[static_cast<size_t>(slot)];
          if (unit.seen && unit.state > 0x16) {
            ++state.kills_dead;
          }
        }
      }
      if (state.kills_dead >= objectives.kill_count) {
        state.winner = kPlayerGang;
        state.end = MissionEnd::Win;
      }
    }
    state.protect_dead = false;
    if (objectives.protect && objectives.protect_slot < kMapUnits) {
      state.protect_dead = DeadState(roster.slots[objectives.protect_slot]);
    }
    if (state.end == MissionEnd::Play && state.protect_dead) {
      state.end = MissionEnd::Lose;
      state.winner = -1;
    }
  }
  // Step 5. Session below 2 players wins. Single-device with 0 opponents
  // reports session_players 1. A later step does not clear a win already set.
  if (session_players < 2) {
    state.winner = kPlayerGang;
    state.end = MissionEnd::Win;
  }
  return state;
}

std::string FormatObjective(const MissionObjectives& objectives, const ObjectiveState& state) {
  const int need = (objectives.kill_count == 1 || objectives.kill_count == 2) ? objectives.kill_count : 0;
  std::ostringstream out;
  out << "objective tick=" << state.tick << " end=" << EndName(state.end) << " player=" << state.gang_alive[0]
      << " yellow=" << state.gang_alive[1] << " blue=" << state.gang_alive[2] << " green=" << state.gang_alive[3]
      << " wipe=" << (state.wipe_met ? 1 : 0) << " kills=" << state.kills_dead << "/" << need
      << " protect=" << (state.protect_dead ? 1 : 0) << " reach=" << (state.reach_met ? 1 : 0)
      << " winner=" << state.winner;
  return out.str();
}

std::string FormatResult(const ObjectiveState& state) {
  return "result " + EndName(state.end) + " tick=" + std::to_string(state.tick);
}

void MissionWatch::Reset(const MissionMap& map, const std::string& path) {
  load_ = ReadMissionLoad(map);
  state_ = {};
  prev_ms_ = 0;
  stepped_ = false;
  skirmish_ = false;
  session_players_ = 0;
  load_log_ = FormatMissionLoad(load_, path);
}

void MissionWatch::ArmSkirmish(int session_players) {
  skirmish_ = true;
  session_players_ = session_players;
}

std::string MissionWatch::Step(const Roster& roster, int64_t prev_ms, int64_t now_ms) {
  if (state_.end != MissionEnd::Play) {
    return {};
  }
  const bool periodic = prev_ms / kMissionCheckMs != now_ms / kMissionCheckMs && now_ms >= prev_ms;
  const ObjectiveState next = skirmish_ ? EvaluateSkirmish(load_.objectives, roster, state_, prev_ms, now_ms, session_players_)
                                        : EvaluateObjectives(load_.objectives, roster, state_, prev_ms, now_ms);
  const bool ended = next.end != state_.end;
  state_ = next;
  prev_ms_ = now_ms;
  stepped_ = true;
  if (!periodic && !ended && !next.reach_met) {
    return {};
  }
  std::string line = FormatObjective(load_.objectives, state_);
  if (ended) {
    line += "\n";
    line += FormatResult(state_);
  }
  return line;
}

std::string MissionWatch::FinalLine() const {
  if (!stepped_ || state_.end != MissionEnd::Play) {
    return {};
  }
  return FormatResult(state_);
}

std::string Campaign::MapFor(int mission) const {
  if (!loaded || mission < 1) {
    return kCampaignMiss;
  }
  const std::string key = "m" + std::to_string(mission);
  return ProfileString(text, "CAMPAIGN", key, kCampaignMiss, kProfileChars);
}

Campaign LoadCampaign(const std::string& data_root, std::string* note) {
  Campaign campaign;
  if (data_root.empty()) {
    if (note) {
      *note = "campaign: no data directory";
    }
    return campaign;
  }
  const ResolvedPath cfg = ResolveDataFile(data_root, "res/beatdown.cfg");
  std::string cfg_text;
  if (cfg.error.empty()) {
    std::string read_error;
    cfg_text = ReadTextFile(cfg.path, &read_error);
    if (!read_error.empty() && note) {
      *note = read_error;
    }
  }
  // cfg.md, for an engine: a missing Campaign key defaults to beatdown.cpg.
  // The exe's own missing-key default is "err"; that guess is not used here.
  campaign.filename = ProfileString(cfg_text, "SYSTEM", "Campaign", "beatdown.cpg", kProfileChars);
  const std::string fps = ProfileString(cfg_text, "SYSTEM", "DisplayFPS", "1", kProfileChars);
  campaign.display_fps = fps != "0";
  if (campaign.filename.empty() || campaign.filename == kCampaignMiss) {
    if (note && note->empty()) {
      *note = "campaign file is err";
    }
    return campaign;
  }
  const ResolvedPath cpg = ResolveDataFile(data_root, "res/" + campaign.filename);
  if (!cpg.error.empty()) {
    if (note && note->empty()) {
      *note = "campaign file not found: res/" + campaign.filename;
    }
    return campaign;
  }
  std::string read_error;
  campaign.text = ReadTextFile(cpg.path, &read_error);
  if (!read_error.empty()) {
    if (note && note->empty()) {
      *note = read_error;
    }
    return campaign;
  }
  campaign.loaded = true;
  if (note && note->empty()) {
    *note = "campaign " + campaign.filename;
  }
  return campaign;
}

std::string ProgressPath() {
  if (const char* forced = std::getenv("BEATDOWN_PROGRESS")) {
    if (forced[0] != '\0') {
      return forced;
    }
  }
  std::string base;
  if (const char* xdg = std::getenv("XDG_DATA_HOME")) {
    if (xdg[0] != '\0') {
      base = xdg;
    }
  }
  if (base.empty()) {
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
      return {};
    }
    base = std::string(home) + "/.local/share";
  }
  return base + "/beatdown/campaign.progress";
}

bool SaveProgress(const std::string& path, const Profile& profile, std::string* error) {
  if (path.empty()) {
    if (error) {
      *error = "campaign progress path is empty";
    }
    return false;
  }
  std::error_code ec;
  const std::filesystem::path file(path);
  if (file.has_parent_path()) {
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec) {
      if (error) {
        *error = "cannot create " + file.parent_path().string();
      }
      return false;
    }
  }
  std::string name = profile.name;
  for (char& ch : name) {
    if (ch == '\n' || ch == '\r') {
      ch = ' ';
    }
  }
  if (name.size() > 79) {
    name.resize(79);
  }
  std::ofstream out(path, std::ios::trunc);
  if (!out) {
    if (error) {
      *error = "cannot write " + path;
    }
    return false;
  }
  out << "bdprogress 1\n";
  out << "name " << name << "\n";
  out << "next " << static_cast<unsigned>(profile.next) << "\n";
  out << "score " << profile.score << "\n";
  if (!out) {
    if (error) {
      *error = "cannot write " + path;
    }
    return false;
  }
  return true;
}

Profile LoadProgress(const std::string& path, std::string* error) {
  Profile profile;
  if (path.empty()) {
    if (error) {
      *error = "campaign progress path is empty";
    }
    return profile;
  }
  std::ifstream in(path);
  if (!in) {
    return profile;
  }
  std::string header;
  if (!std::getline(in, header)) {
    if (error) {
      *error = "campaign progress is empty";
    }
    return profile;
  }
  if (!header.empty() && header.back() == '\r') {
    header.pop_back();
  }
  if (header != "bdprogress 1") {
    if (error) {
      *error = "campaign progress version is not 1";
    }
    return profile;
  }
  bool saw_name = false;
  bool saw_next = false;
  bool saw_score = false;
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.rfind("name ", 0) == 0) {
      profile.name = Trim(line.substr(5));
      if (profile.name.size() > 79) {
        profile.name.resize(79);
      }
      saw_name = true;
    } else if (line.rfind("next ", 0) == 0) {
      uint32_t value = 0;
      if (!ParseU32(Trim(line.substr(5)), value) || value < 1 || value > 65535) {
        if (error) {
          *error = "campaign progress next mission is invalid";
        }
        return Profile{};
      }
      profile.next = static_cast<uint16_t>(value);
      saw_next = true;
    } else if (line.rfind("score ", 0) == 0) {
      uint32_t value = 0;
      if (!ParseU32(Trim(line.substr(6)), value)) {
        if (error) {
          *error = "campaign progress score is invalid";
        }
        return Profile{};
      }
      profile.score = value;
      saw_score = true;
    }
  }
  if (!saw_name || !saw_next || !saw_score || profile.name.empty()) {
    if (error) {
      *error = "campaign progress is incomplete";
    }
    return Profile{};
  }
  profile.saved = true;
  return profile;
}

Profile ApplyMissionResult(Profile profile, MissionEnd end, int mission_score) {
  if (end != MissionEnd::Win) {
    return profile;
  }
  // TODO(docs/formats/cpg.md): +0x5c is only a guess. Score is added on a win
  // (docs/rules/economy.md) and the next mission number goes up by one.
  int64_t sum = static_cast<int64_t>(profile.score) + static_cast<int64_t>(mission_score);
  if (sum < 0) {
    sum = 0;
  }
  if (sum > 4294967295LL) {
    sum = 4294967295LL;
  }
  profile.score = static_cast<uint32_t>(sum);
  if (profile.next < 65535) {
    profile.next = static_cast<uint16_t>(profile.next + 1);
  }
  profile.saved = true;
  return profile;
}

bool IsMultiplayerMap(const std::string& relative_path) {
  std::string base = relative_path;
  const size_t slash = base.find_last_of("/\\");
  if (slash != std::string::npos) {
    base = base.substr(slash + 1);
  }
  for (char& ch : base) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return base.size() > 5 && base.compare(0, 2, "mp") == 0 && base.compare(base.size() - 4, 4, ".map") == 0;
}

} // namespace bd
