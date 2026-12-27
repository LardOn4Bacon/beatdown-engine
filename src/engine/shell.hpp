#pragma once

#include "engine/campaign.hpp"
#include "engine/framebuffer.hpp"
#include "engine/play.hpp"
#include "engine/settings.hpp"

#include <string>
#include <vector>

namespace bd {

// No menu art or menu font is specified in docs/formats. This is the
// engine-drawn fallback (the bitmap font in font.cpp).

enum class ShellScreen {
  Hidden,
  Main,
  Campaign,
  Briefing,
  Skirmish,
  Options,
  Pause,
  Result,
  Ending
};

enum class PlayKind { None, Campaign, Skirmish, Direct };

struct ShellCommand {
  enum class Kind { None, Quit, OpenViewer, StartMission, CloseMission, OpenOsk } kind = Kind::None;
  std::string path;
  int mission = 0;
  // -1: every opponent slot the map occupies. 0: spec delete. 1-3: keep that many.
  int opponents = -1;
  int predict = 1;
  int difficulty = static_cast<int>(SkirmishDifficulty::Normal);
  bool multiplayer = false;
};

class Shell {
 public:
  ShellScreen screen = ShellScreen::Main;

  void Attach(const std::string& data_root);
  std::string DrainLog();

  void Show(ShellScreen next);
  bool TextField() const;
  void SetName(std::string text);
  const std::string& name() const { return name_; }
  bool show_fps() const { return show_fps_; }
  int music_volume() const { return settings_.music_volume; }
  int sfx_volume() const { return settings_.sfx_volume; }
  bool skip_intro() const { return settings_.skip_intro; }
  int scale_mode() const { return settings_.scale_mode; }
  // --scale / BEATDOWN_SCALE. Replaces the loaded setting for this run.
  // The options menu can still change it afterwards.
  void SetScaleMode(int mode);
  // --debug / BEATDOWN_DEBUG. The VIEWER row is omitted without it.
  void SetDebug(bool enabled);
  MissionEnd result_end() const { return result_end_; }

  void Move(int dir);
  void Adjust(int dir);
  int Hit(int x, int y) const;
  void SetIndex(int index);

  ShellCommand Confirm();
  ShellCommand Cancel();
  ShellCommand PauseKey();

  // --mission NAME, or a campaign key. mission is 0 when the path is not in
  // the campaign list.
  ShellCommand ResolveMission(const std::string& name) const;

  void OnStarted();
  void OnViewer();
  void Arm(PlayKind kind, int mission, const std::string& path);
  // The mission in play just ended. Saves a campaign win immediately.
  void SetResult(MissionEnd end, int tick, int score);

  // Menus do not draw a cursor. Mouse clicks still use the last pointer position.
  void Draw(Framebuffer& fb, int cursor_x, int cursor_y);

  PlayKind kind() const { return kind_; }
  int mission() const { return mission_; }

 private:
  struct Item {
    std::string label;
    int action = 0;
  };
  struct Row {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
  };

  std::vector<Item> Items() const;
  int MapOpponentDefault() const;
  int ShownOpponents() const;
  bool OpenBriefing(const std::string& path, int mission, PlayKind kind, ShellScreen back);
  void Save(const Profile& profile);
  void SaveOptions();
  void Nudge(int action, int dir);
  void CycleDifficulty(int dir);
  void Note(const std::string& line);

  std::string root_;
  Campaign campaign_{};
  Profile profile_{};
  std::string progress_path_;
  std::string pending_log_;

  std::string name_ = "PLAYER";
  bool show_fps_ = true;
  Settings settings_{};
  int index_ = 0;
  int map_index_ = 0;
  // Menu values. opponents_ < 0 means "all slots this map occupies" (1-3).
  int opponents_ = -1;
  int predict_ = 1;
  int difficulty_ = static_cast<int>(SkirmishDifficulty::Normal);
  bool debug_ = false;
  std::vector<std::string> skirmish_;

  PlayKind kind_ = PlayKind::None;
  int mission_ = 0;
  std::string path_;
  std::string title_;
  std::string briefing_;
  ShellScreen back_ = ShellScreen::Main;
  bool result_set_ = false;
  MissionEnd result_end_ = MissionEnd::Play;
  int result_tick_ = 0;
  int result_score_ = 0;

  std::vector<Row> rows_;
};

Roster RosterFromPlay(const Playfield& play);

} // namespace bd
