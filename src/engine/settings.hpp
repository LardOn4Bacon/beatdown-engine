#pragma once

#include <string>

namespace bd {

// Engine options. This is not a game format. The file is
// $BEATDOWN_CONFIG_DIR/settings.cfg, else $XDG_CONFIG_HOME/beatdown/settings.cfg,
// else $HOME/.config/beatdown/settings.cfg.
// Unknown keys (for example data= and music= read by the launcher) are kept.

struct Settings {
  int music_volume = 80;
  int sfx_volume = 80;
  bool skip_intro = false;
  // 0 fits the largest integer scale. 1, 2, and 3 ask for that factor,
  // clamped so the frame still fits the window.
  int scale_mode = 0;
  bool show_fps = true;
  bool show_fps_set = false;
  // Skirmish menu. 0 easy, 1 normal, 2 hard. Not a decoded cfg key.
  int skirmish_difficulty = 1;
  bool skirmish_difficulty_set = false;
};

std::string ConfigDir();
Settings LoadSettings(std::string* error);
bool SaveSettings(const Settings& settings, std::string* error);

// key=value from beatdown.conf. Empty when the key is absent.
std::string ConfValue(const std::string& text, const std::string& key);
std::string ReadConfFile(const std::string& path, const std::string& key);

}  // namespace bd
