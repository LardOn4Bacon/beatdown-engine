#include "engine/shell.hpp"

#include "engine/datadir.hpp"
#include "engine/font.hpp"
#include "engine/skirmish.hpp"

#include <algorithm>
#include <cctype>

namespace bd {
namespace {

constexpr Color kBg{26, 26, 26, 255};
constexpr Color kInk{232, 224, 208, 255};
constexpr Color kFocus{244, 208, 63, 255};
constexpr Color kPanel{18, 22, 28, 255};
constexpr Color kDim{150, 156, 164, 255};

constexpr int kActCampaign = 1;
constexpr int kActContinue = 2;
constexpr int kActSkirmish = 3;
constexpr int kActOptions = 4;
constexpr int kActViewer = 5;
constexpr int kActQuit = 6;
constexpr int kActName = 7;
constexpr int kActBegin = 8;
constexpr int kActBrief = 9;
constexpr int kActMap = 10;
constexpr int kActOpponents = 11;
constexpr int kActPredict = 22;
constexpr int kActDifficulty = 23;
constexpr int kActSkirmishStart = 12;
constexpr int kActFps = 13;
constexpr int kActMusic = 18;
constexpr int kActSfx = 19;
constexpr int kActSkip = 20;
constexpr int kActScale = 21;
constexpr int kActResume = 14;
constexpr int kActAbort = 15;
constexpr int kActResult = 16;
constexpr int kActEnding = 17;

std::string Upper(std::string text) {
  for (char& ch : text) {
    if (ch >= 'a' && ch <= 'z') {
      ch = static_cast<char>(ch - 'a' + 'A');
    }
  }
  return text;
}

std::string Clip(std::string text, size_t max_chars) {
  if (text.size() > max_chars) {
    text.resize(max_chars);
  }
  return text;
}

std::string FileName(const std::string& path) {
  const size_t slash = path.find_last_of("/\\");
  if (slash == std::string::npos) {
    return path;
  }
  return path.substr(slash + 1);
}

bool SamePath(const std::string& a, const std::string& b) {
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

bool InMapsDir(const std::string& relative) {
  const size_t slash = relative.find_last_of("/\\");
  if (slash == std::string::npos) {
    return false;
  }
  return SamePath(relative.substr(0, slash), "maps");
}

std::string CleanName(std::string text) {
  for (char& ch : text) {
    if (ch == '\n' || ch == '\r') {
      ch = ' ';
    }
  }
  text = Clip(text, 79);
  return text;
}

} // namespace

Roster RosterFromPlay(const Playfield& play) {
  Roster roster;
  for (int i = 0; i < kMapUnits; ++i) {
    SlotSnap& slot = roster.slots[static_cast<size_t>(i)];
    slot.seen = play.slot_seen(i);
    slot.state = play.state(i);
    slot.hp = play.hp(i);
    slot.cell_x = play.cell_x(i);
    slot.cell_y = play.cell_y(i);
  }
  return roster;
}

void Shell::Note(const std::string& line) {
  if (line.empty()) {
    return;
  }
  pending_log_ += line;
  if (pending_log_.back() != '\n') {
    pending_log_ += '\n';
  }
}

std::string Shell::DrainLog() {
  std::string out;
  out.swap(pending_log_);
  return out;
}

void Shell::Attach(const std::string& data_root) {
  root_ = data_root;
  std::string note;
  campaign_ = LoadCampaign(data_root, &note);
  Note(note);
  show_fps_ = campaign_.display_fps;
  std::string settings_error;
  settings_ = LoadSettings(&settings_error);
  if (!settings_error.empty()) {
    Note(settings_error);
  }
  if (settings_.show_fps_set) {
    show_fps_ = settings_.show_fps;
  } else {
    settings_.show_fps = show_fps_;
  }
  difficulty_ = static_cast<int>(SkirmishDifficulty::Normal);
  if (settings_.skirmish_difficulty_set) {
    difficulty_ = ClampSkirmishDifficulty(settings_.skirmish_difficulty);
  }
  settings_.skirmish_difficulty = difficulty_;
  progress_path_ = ProgressPath();
  std::string error;
  profile_ = LoadProgress(progress_path_, &error);
  if (!error.empty()) {
    Note("campaign progress: " + error);
  }
  if (!profile_.saved) {
    profile_.name = "PLAYER";
    profile_.next = 1;
    profile_.score = 0;
  }
  name_ = profile_.name;
  skirmish_.clear();
  map_index_ = 0;
  if (data_root.empty()) {
    return;
  }
  const DataDirList listed = ListMapFiles(data_root);
  if (!listed.error.empty()) {
    Note(listed.error);
    return;
  }
  for (const std::string& file : listed.files) {
    if (InMapsDir(file) && IsMultiplayerMap(file)) {
      skirmish_.push_back(file);
    }
  }
}

void Shell::Show(ShellScreen next) {
  screen = next;
  index_ = 0;
  const char* label = "main";
  switch (next) {
    case ShellScreen::Hidden:
      return;
    case ShellScreen::Main:
      label = "main";
      break;
    case ShellScreen::Campaign:
      label = "campaign";
      break;
    case ShellScreen::Briefing:
      label = "briefing";
      break;
    case ShellScreen::Skirmish:
      label = "skirmish";
      break;
    case ShellScreen::Options:
      label = "options";
      break;
    case ShellScreen::Pause:
      label = "pause";
      break;
    case ShellScreen::Result:
      label = "result";
      break;
    case ShellScreen::Ending:
      label = "ending";
      break;
  }
  Note(std::string("menu ") + label);
}

bool Shell::TextField() const { return screen == ShellScreen::Campaign && index_ == 0; }

void Shell::SetName(std::string text) {
  name_ = CleanName(std::move(text));
  if (name_.empty()) {
    name_ = "PLAYER";
  }
}

void Shell::Save(const Profile& profile) {
  profile_ = profile;
  profile_.saved = true;
  std::string error;
  if (!SaveProgress(progress_path_, profile, &error)) {
    Note(error.empty() ? "campaign progress was not saved" : error);
  }
}

bool Shell::OpenBriefing(const std::string& path, int mission, PlayKind kind, ShellScreen back) {
  if (path.empty() || path == kCampaignMiss) {
    // cpg.md: a missing m<N> key plays nichodon.smk and returns to the menu.
    // TODO(docs/formats): no intro filename is specified. nichodon.smk is the
    // only movie name. The player runs when that file is in the data folder.
    Note("campaign finished nichodon.smk");
    kind_ = PlayKind::None;
    Show(ShellScreen::Ending);
    return false;
  }
  if (root_.empty()) {
    Note("campaign needs a data directory");
    return false;
  }
  const ResolvedPath file = ResolveDataFile(root_, path);
  if (!file.error.empty()) {
    Note("map file not found: " + path);
    return false;
  }
  const FileBytes bytes = ReadFileBytes(file.path);
  if (!bytes.error.empty()) {
    Note(bytes.error);
    return false;
  }
  const Result<MissionMap> map = ParseMap(bytes.bytes.data(), bytes.bytes.size());
  if (!map) {
    Note(map.error);
    return false;
  }
  path_ = path;
  mission_ = mission;
  kind_ = kind;
  back_ = back;
  title_ = map.value.title;
  briefing_ = map.value.briefing;
  Show(ShellScreen::Briefing);
  return true;
}

int Shell::MapOpponentDefault() const {
  // docs/rules/skirmish-setup.md section 2. Default is every opponent slot the
  // map occupies, clamped to the menu's 1-3 range.
  if (skirmish_.empty() || map_index_ < 0 || map_index_ >= static_cast<int>(skirmish_.size()) || root_.empty()) {
    return 1;
  }
  const ResolvedPath file = ResolveDataFile(root_, skirmish_[static_cast<size_t>(map_index_)]);
  if (!file.error.empty()) {
    return 1;
  }
  const FileBytes bytes = ReadFileBytes(file.path);
  if (!bytes.error.empty()) {
    return 1;
  }
  const Result<MissionMap> map = ParseMap(bytes.bytes.data(), bytes.bytes.size());
  if (!map) {
    return 1;
  }
  int count = SkirmishOpponentSlots(map.value);
  if (count < 1) {
    return 1;
  }
  if (count > 3) {
    return 3;
  }
  return count;
}

int Shell::ShownOpponents() const {
  if (opponents_ >= 1 && opponents_ <= 3) {
    return opponents_;
  }
  return MapOpponentDefault();
}

std::vector<Shell::Item> Shell::Items() const {
  std::vector<Item> items;
  switch (screen) {
    case ShellScreen::Hidden:
      break;
    case ShellScreen::Main:
      items.push_back({"CAMPAIGN", kActCampaign});
      items.push_back({"CONTINUE", kActContinue});
      items.push_back({"SKIRMISH", kActSkirmish});
      items.push_back({"OPTIONS", kActOptions});
      // Palette and sprite browser. Hidden unless --debug / BEATDOWN_DEBUG.
      if (debug_) {
        items.push_back({"VIEWER", kActViewer});
      }
      items.push_back({"QUIT", kActQuit});
      break;
    case ShellScreen::Campaign:
      items.push_back({"NAME " + Upper(Clip(name_, 16)), kActName});
      items.push_back({"START", kActBegin});
      break;
    case ShellScreen::Briefing:
      // TODO(docs/formats/cpg.md): the briefing screen's second option is an
      // open question. One START is shown, and a win still advances progress.
      items.push_back({"START", kActBrief});
      break;
    case ShellScreen::Skirmish:
      if (skirmish_.empty()) {
        items.push_back({"NO MP MAPS", kActMap});
      } else {
        items.push_back({"MAP " + Upper(Clip(FileName(skirmish_[static_cast<size_t>(map_index_)]), 18)), kActMap});
      }
      items.push_back({"OPPONENTS " + std::to_string(ShownOpponents()), kActOpponents});
      items.push_back({std::string("PREDICT ") + SkirmishPredictName(predict_), kActPredict});
      items.push_back({std::string("DIFFICULTY ") + SkirmishDifficultyName(difficulty_), kActDifficulty});
      items.push_back({"START", kActSkirmishStart});
      break;
    case ShellScreen::Options:
      items.push_back({"MUSIC " + std::to_string(settings_.music_volume), kActMusic});
      items.push_back({"SFX " + std::to_string(settings_.sfx_volume), kActSfx});
      items.push_back({std::string("SKIP INTRO ") + (settings_.skip_intro ? "ON" : "OFF"), kActSkip});
      items.push_back({std::string("SCALE ") + (settings_.scale_mode <= 0 ? "FIT" : std::to_string(settings_.scale_mode) + "X"),
                       kActScale});
      items.push_back({std::string("FPS ") + (show_fps_ ? "ON" : "OFF"), kActFps});
      break;
    case ShellScreen::Pause:
      items.push_back({"RESUME", kActResume});
      items.push_back({"ABORT", kActAbort});
      break;
    case ShellScreen::Result:
      items.push_back({"CONTINUE", kActResult});
      break;
    case ShellScreen::Ending:
      items.push_back({"MAIN MENU", kActEnding});
      break;
  }
  return items;
}

void Shell::Move(int dir) {
  if (dir == 0 || screen == ShellScreen::Hidden) {
    return;
  }
  const int count = static_cast<int>(Items().size());
  if (count < 1) {
    return;
  }
  index_ = (index_ + dir + count) % count;
}

void Shell::SaveOptions() {
  settings_.show_fps = show_fps_;
  settings_.show_fps_set = true;
  std::string error;
  if (!SaveSettings(settings_, &error)) {
    Note(error.empty() ? "settings were not saved" : error);
  }
}

void Shell::SetScaleMode(int mode) {
  if (mode < 0) {
    mode = 0;
  }
  settings_.scale_mode = mode;
}

void Shell::SetDebug(bool enabled) { debug_ = enabled; }

void Shell::CycleDifficulty(int dir) {
  if (dir == 0) {
    return;
  }
  int next = difficulty_ + (dir < 0 ? -1 : 1);
  if (next < static_cast<int>(SkirmishDifficulty::Easy)) {
    next = static_cast<int>(SkirmishDifficulty::Hard);
  } else if (next > static_cast<int>(SkirmishDifficulty::Hard)) {
    next = static_cast<int>(SkirmishDifficulty::Easy);
  }
  difficulty_ = next;
  settings_.skirmish_difficulty = difficulty_;
  settings_.skirmish_difficulty_set = true;
  Note(std::string("skirmish difficulty=") + SkirmishDifficultyName(difficulty_));
  SaveOptions();
}

void Shell::Nudge(int action, int dir) {
  if (dir == 0) {
    return;
  }
  if (action == kActMusic) {
    settings_.music_volume = std::clamp(settings_.music_volume + dir * 10, 0, 100);
    Note("options music=" + std::to_string(settings_.music_volume));
  } else if (action == kActSfx) {
    settings_.sfx_volume = std::clamp(settings_.sfx_volume + dir * 10, 0, 100);
    Note("options sfx=" + std::to_string(settings_.sfx_volume));
  } else if (action == kActSkip) {
    settings_.skip_intro = !settings_.skip_intro;
    Note(std::string("options skip_intro=") + (settings_.skip_intro ? "1" : "0"));
  } else if (action == kActScale) {
    int mode = settings_.scale_mode;
    if (mode < 0 || mode > 3) {
      mode = 0;
    }
    settings_.scale_mode = (mode + (dir < 0 ? 3 : 1)) % 4;
    Note("options scale=" + std::to_string(settings_.scale_mode));
  } else {
    return;
  }
  SaveOptions();
}

void Shell::Adjust(int dir) {
  if (dir == 0 || (screen != ShellScreen::Skirmish && screen != ShellScreen::Options)) {
    return;
  }
  const std::vector<Item> items = Items();
  if (index_ < 0 || index_ >= static_cast<int>(items.size())) {
    return;
  }
  if (screen == ShellScreen::Options) {
    Nudge(items[static_cast<size_t>(index_)].action, dir);
    return;
  }
  // D-pad left/right and the left stick both arrive here (app.cpp). Same as options.
  if (items[static_cast<size_t>(index_)].action == kActMap && !skirmish_.empty()) {
    const int count = static_cast<int>(skirmish_.size());
    map_index_ = (map_index_ + dir + count) % count;
    // A new map's default is every opponent slot that map occupies.
    opponents_ = -1;
    Note("skirmish map=" + skirmish_[static_cast<size_t>(map_index_)]);
  } else if (items[static_cast<size_t>(index_)].action == kActOpponents) {
    int count = ShownOpponents() + dir;
    if (count < 1) {
      count = 3;
    } else if (count > 3) {
      count = 1;
    }
    opponents_ = count;
    Note("skirmish opponents=" + std::to_string(opponents_));
  } else if (items[static_cast<size_t>(index_)].action == kActPredict) {
    int next = predict_ + (dir < 0 ? -1 : 1);
    if (next < static_cast<int>(SkirmishPredict::Steady)) {
      next = static_cast<int>(SkirmishPredict::Wild);
    } else if (next > static_cast<int>(SkirmishPredict::Wild)) {
      next = static_cast<int>(SkirmishPredict::Steady);
    }
    predict_ = next;
    Note(std::string("skirmish predict=") + SkirmishPredictName(predict_));
  } else if (items[static_cast<size_t>(index_)].action == kActDifficulty) {
    CycleDifficulty(dir);
  }
}

int Shell::Hit(int x, int y) const {
  for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
    const Row& row = rows_[static_cast<size_t>(i)];
    if (x >= row.x && y >= row.y && x < row.x + row.w && y < row.y + row.h) {
      return i;
    }
  }
  return -1;
}

void Shell::SetIndex(int index) { index_ = index; }

ShellCommand Shell::ResolveMission(const std::string& name) const {
  ShellCommand command;
  const bool keyed = !name.empty() && (name[0] == 'm' || name[0] == 'M') && name.find('/') == std::string::npos &&
                     name.find('\\') == std::string::npos && name.find('.') == std::string::npos;
  if (keyed) {
    bool digits = name.size() > 1 && name.size() <= 5;
    for (size_t i = 1; digits && i < name.size(); ++i) {
      if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
        digits = false;
      }
    }
    if (digits) {
      int mission = 0;
      for (size_t i = 1; i < name.size(); ++i) {
        mission = mission * 10 + (name[i] - '0');
      }
      command.mission = mission;
      command.path = campaign_.MapFor(mission);
      command.kind = ShellCommand::Kind::StartMission;
      if (command.path == kCampaignMiss) {
        command.kind = ShellCommand::Kind::None;
        command.path.clear();
      }
      return command;
    }
  }
  command.path = name;
  command.kind = ShellCommand::Kind::StartMission;
  command.multiplayer = IsMultiplayerMap(name);
  for (int mission = 1; mission < 1000; ++mission) {
    const std::string path = campaign_.MapFor(mission);
    if (path == kCampaignMiss) {
      break;
    }
    if (SamePath(path, name)) {
      command.mission = mission;
      command.multiplayer = false;
      break;
    }
  }
  return command;
}

void Shell::OnStarted() {
  result_set_ = false;
  screen = ShellScreen::Hidden;
}

void Shell::Arm(PlayKind kind, int mission, const std::string& path) {
  kind_ = kind;
  mission_ = mission;
  path_ = path;
  result_set_ = false;
  screen = ShellScreen::Hidden;
}

void Shell::OnViewer() { screen = ShellScreen::Hidden; }

void Shell::SetResult(MissionEnd end, int tick, int score) {
  if (result_set_ || end == MissionEnd::Play) {
    return;
  }
  result_set_ = true;
  result_end_ = end;
  result_tick_ = tick;
  result_score_ = score;
  Note(std::string("end screen ") + (end == MissionEnd::Win ? "WIN" : "LOSS"));
  if (kind_ == PlayKind::Campaign && mission_ > 0 && mission_ == profile_.next) {
    if (end == MissionEnd::Win) {
      profile_ = ApplyMissionResult(profile_, end, score);
      Save(profile_);
      const std::string next = campaign_.MapFor(profile_.next);
      if (next == kCampaignMiss) {
        Note("campaign advance next=" + std::to_string(profile_.next) + " score=" + std::to_string(profile_.score));
        Note("campaign finished nichodon.smk");
      } else {
        Note("campaign advance next=" + std::to_string(profile_.next) + " score=" + std::to_string(profile_.score));
      }
    }
  }
  Show(ShellScreen::Result);
}

ShellCommand Shell::Confirm() {
  ShellCommand command;
  const std::vector<Item> items = Items();
  if (index_ < 0 || index_ >= static_cast<int>(items.size())) {
    return command;
  }
  switch (items[static_cast<size_t>(index_)].action) {
    case kActCampaign:
      name_ = profile_.saved ? profile_.name : name_;
      Show(ShellScreen::Campaign);
      break;
    case kActContinue:
      if (!profile_.saved) {
        Note("campaign no save");
        break;
      }
      OpenBriefing(campaign_.MapFor(profile_.next), profile_.next, PlayKind::Campaign, ShellScreen::Main);
      break;
    case kActSkirmish:
      Show(ShellScreen::Skirmish);
      break;
    case kActOptions:
      Show(ShellScreen::Options);
      break;
    case kActViewer:
      command.kind = ShellCommand::Kind::OpenViewer;
      break;
    case kActQuit:
      command.kind = ShellCommand::Kind::Quit;
      break;
    case kActName:
      command.kind = ShellCommand::Kind::OpenOsk;
      break;
    case kActBegin: {
      Profile fresh;
      fresh.name = name_.empty() ? "PLAYER" : name_;
      fresh.next = 1;
      fresh.score = 0;
      fresh.saved = true;
      Save(fresh);
      name_ = profile_.name;
      OpenBriefing(campaign_.MapFor(1), 1, PlayKind::Campaign, ShellScreen::Campaign);
      break;
    }
    case kActBrief:
      command.kind = ShellCommand::Kind::StartMission;
      command.path = path_;
      command.mission = mission_;
      command.multiplayer = kind_ == PlayKind::Skirmish || IsMultiplayerMap(path_);
      command.opponents = opponents_ >= 1 && opponents_ <= 3 ? opponents_ : -1;
      command.predict = predict_;
      command.difficulty = difficulty_;
      if (kind_ == PlayKind::Skirmish) {
        // docs/rules/skirmish-setup.md section 3, plus the computer-opponent
        // deviation in docs/engine/skirmish-ai.md. -1 keeps every occupied slot.
        Note("skirmish map=" + path_ + " opponents=" + std::to_string(command.opponents) +
             " predict=" + SkirmishPredictName(command.predict) +
             " difficulty=" + SkirmishDifficultyName(command.difficulty));
      }
      break;
    case kActMap:
    case kActOpponents:
    case kActPredict:
      break;
    case kActDifficulty:
      CycleDifficulty(1);
      break;
    case kActSkirmishStart:
      if (skirmish_.empty()) {
        Note("skirmish: no mp maps");
        break;
      }
      if (OpenBriefing(skirmish_[static_cast<size_t>(map_index_)], 0, PlayKind::Skirmish, ShellScreen::Skirmish)) {
        mission_ = 0;
      }
      break;
    case kActMusic:
    case kActSfx:
    case kActSkip:
    case kActScale:
      Nudge(items[static_cast<size_t>(index_)].action, 1);
      break;
    case kActFps:
      show_fps_ = !show_fps_;
      Note(std::string("options fps=") + (show_fps_ ? "1" : "0"));
      SaveOptions();
      break;
    case kActResume:
      screen = ShellScreen::Hidden;
      break;
    case kActAbort:
      result_set_ = false;
      kind_ = PlayKind::None;
      Show(ShellScreen::Main);
      command.kind = ShellCommand::Kind::CloseMission;
      break;
    case kActResult:
      if (kind_ == PlayKind::Campaign) {
        const std::string next = campaign_.MapFor(profile_.next);
        if (next == kCampaignMiss) {
          Show(ShellScreen::Ending);
          command.kind = ShellCommand::Kind::CloseMission;
          break;
        }
        if (result_end_ == MissionEnd::Win) {
          OpenBriefing(next, profile_.next, PlayKind::Campaign, ShellScreen::Main);
        } else {
          OpenBriefing(path_, mission_, PlayKind::Campaign, ShellScreen::Main);
        }
        command.kind = ShellCommand::Kind::CloseMission;
        break;
      }
      if (kind_ == PlayKind::Skirmish) {
        Show(ShellScreen::Skirmish);
      } else {
        Show(ShellScreen::Main);
      }
      command.kind = ShellCommand::Kind::CloseMission;
      break;
    case kActEnding:
      Show(ShellScreen::Main);
      command.kind = ShellCommand::Kind::CloseMission;
      break;
    default:
      break;
  }
  return command;
}

ShellCommand Shell::Cancel() {
  ShellCommand command;
  if (screen == ShellScreen::Pause) {
    screen = ShellScreen::Hidden;
    return command;
  }
  if (screen == ShellScreen::Result || screen == ShellScreen::Ending) {
    return Confirm();
  }
  if (screen == ShellScreen::Briefing) {
    const ShellScreen back = back_;
    Show(back);
    return command;
  }
  if (screen != ShellScreen::Main && screen != ShellScreen::Hidden) {
    Show(ShellScreen::Main);
  }
  return command;
}

ShellCommand Shell::PauseKey() {
  ShellCommand command;
  if (screen == ShellScreen::Hidden) {
    Show(ShellScreen::Pause);
    return command;
  }
  if (screen == ShellScreen::Pause) {
    screen = ShellScreen::Hidden;
    return command;
  }
  if (screen == ShellScreen::Result) {
    return Confirm();
  }
  return command;
}

void Shell::Draw(Framebuffer& fb, int cursor_x, int cursor_y) {
  rows_.clear();
  if (screen == ShellScreen::Hidden) {
    return;
  }
  const bool overlay = screen == ShellScreen::Pause || screen == ShellScreen::Result;
  if (!overlay) {
    fb.Clear(kBg);
  }
  const std::vector<Item> items = Items();
  if (index_ >= static_cast<int>(items.size())) {
    index_ = 0;
  }
  const int panel_w = 320;
  int body = 0;
  std::vector<std::string> lines;
  std::string heading = "BEATDOWN";
  if (screen == ShellScreen::Briefing) {
    heading = title_.empty() ? "BRIEFING" : Upper(title_);
    std::string text = briefing_;
    for (char& ch : text) {
      if (ch == '\r') {
        ch = '\n';
      }
    }
    std::string line;
    for (char ch : text) {
      if (ch == '\n') {
        if (!line.empty() && line.back() == '\n') {
          line.pop_back();
        }
        lines.push_back(line);
        line.clear();
      } else {
        line.push_back(ch);
      }
    }
    if (!line.empty()) {
      lines.push_back(line);
    }
    if (static_cast<int>(lines.size()) > 12) {
      lines.resize(12);
    }
    body = static_cast<int>(lines.size()) * 10;
  } else if (screen == ShellScreen::Result) {
    heading = result_end_ == MissionEnd::Win ? "WIN" : "LOSS";
  } else if (screen == ShellScreen::Ending) {
    heading = "CAMPAIGN COMPLETE";
  } else if (screen == ShellScreen::Pause) {
    heading = "PAUSE";
  } else if (screen == ShellScreen::Campaign) {
    heading = "CAMPAIGN";
  } else if (screen == ShellScreen::Skirmish) {
    heading = "SKIRMISH";
  } else if (screen == ShellScreen::Options) {
    heading = "OPTIONS";
  } else if (screen == ShellScreen::Main) {
    heading = "BEATDOWN";
  }
  const int item_h = 22;
  const int head_h = 28;
  int panel_h = head_h + body + static_cast<int>(items.size()) * item_h + 16;
  if (screen == ShellScreen::Result) {
    panel_h += 24;
  }
  if (screen == ShellScreen::Ending) {
    panel_h += 16;
  }
  if (panel_h > fb.height() - 16) {
    panel_h = fb.height() - 16;
  }
  const int x = (fb.width() - panel_w) / 2;
  int y = (fb.height() - panel_h) / 2;
  if (y < 8) {
    y = 8;
  }
  fb.FillRect(x, y, panel_w, panel_h, kPanel);
  fb.StrokeRect(x, y, panel_w, panel_h, kFocus, 2);
  const std::string title = Clip(heading, 24);
  DrawText(fb, x + 12, y + 8, title, kInk, 2);
  int cursor_y_text = y + head_h;
  if (screen == ShellScreen::Briefing) {
    for (const std::string& line : lines) {
      DrawText(fb, x + 12, cursor_y_text, Clip(line, 48), kDim, 1);
      cursor_y_text += 10;
    }
  }
  if (screen == ShellScreen::Result) {
    DrawText(fb, x + 12, cursor_y_text, "TICK " + std::to_string(result_tick_), kInk, 1);
    cursor_y_text += 12;
    DrawText(fb, x + 12, cursor_y_text, "SCORE " + std::to_string(result_score_), kInk, 1);
    cursor_y_text += 12;
  }
  if (screen == ShellScreen::Ending) {
    DrawText(fb, x + 12, cursor_y_text, "NICHODON.SMK", kDim, 1);
    cursor_y_text += 14;
  }
  for (int i = 0; i < static_cast<int>(items.size()); ++i) {
    const int iy = cursor_y_text + i * item_h;
    Row row;
    row.x = x + 8;
    row.y = iy - 2;
    row.w = panel_w - 16;
    row.h = item_h;
    rows_.push_back(row);
    if (i == index_) {
      fb.FillRect(row.x, row.y, row.w, row.h - 4, kFocus);
      DrawText(fb, x + 16, iy, items[static_cast<size_t>(i)].label, Color{20, 16, 8, 255}, 2);
    } else {
      DrawText(fb, x + 16, iy, items[static_cast<size_t>(i)].label, kInk, 2);
    }
  }
  (void)cursor_x;
  (void)cursor_y;
}

} // namespace bd
