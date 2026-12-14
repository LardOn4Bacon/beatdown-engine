#include "engine/settings.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace bd {
namespace {

std::string Trim(std::string text) {
  while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ' || text.back() == '\t')) {
    text.pop_back();
  }
  size_t i = 0;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) {
    ++i;
  }
  return text.substr(i);
}

bool KnownKey(const std::string& key) {
  return key == "music_volume" || key == "sfx_volume" || key == "skip_intro" || key == "scale_mode" ||
         key == "show_fps" || key == "skirmish_difficulty";
}

int ParseDifficulty(const std::string& text) {
  if (text == "easy" || text == "EASY" || text == "0") {
    return 0;
  }
  if (text == "hard" || text == "HARD" || text == "2") {
    return 2;
  }
  return 1;
}

const char* DifficultyName(int difficulty) {
  if (difficulty <= 0) {
    return "easy";
  }
  if (difficulty >= 2) {
    return "hard";
  }
  return "normal";
}

int ClampPercent(int value) {
  if (value < 0) {
    return 0;
  }
  if (value > 100) {
    return 100;
  }
  return value;
}

int ParseScale(const std::string& text) {
  if (text == "fit" || text == "FIT" || text == "0") {
    return 0;
  }
  if (text == "1" || text == "1x" || text == "1X") {
    return 1;
  }
  if (text == "2" || text == "2x" || text == "2X") {
    return 2;
  }
  if (text == "3" || text == "3x" || text == "3X") {
    return 3;
  }
  return 0;
}

const char* ScaleName(int mode) {
  switch (mode) {
    case 1:
      return "1";
    case 2:
      return "2";
    case 3:
      return "3";
    default:
      return "fit";
  }
}

std::string SettingsPath() { return ConfigDir() + "/settings.cfg"; }

void ApplyKey(Settings& settings, const std::string& key, const std::string& value) {
  if (key == "music_volume") {
    settings.music_volume = ClampPercent(std::atoi(value.c_str()));
  } else if (key == "sfx_volume") {
    settings.sfx_volume = ClampPercent(std::atoi(value.c_str()));
  } else if (key == "skip_intro") {
    settings.skip_intro = value == "1" || value == "true" || value == "on";
  } else if (key == "scale_mode") {
    settings.scale_mode = ParseScale(value);
  } else if (key == "show_fps") {
    settings.show_fps = !(value == "0" || value == "false" || value == "off");
    settings.show_fps_set = true;
  } else if (key == "skirmish_difficulty") {
    settings.skirmish_difficulty = ParseDifficulty(value);
    settings.skirmish_difficulty_set = true;
  }
}

}  // namespace

std::string ConfigDir() {
  if (const char* env = std::getenv("BEATDOWN_CONFIG_DIR")) {
    if (env[0] != '\0') {
      return env;
    }
  }
  if (const char* xdg = std::getenv("XDG_CONFIG_HOME")) {
    if (xdg[0] != '\0') {
      return std::string(xdg) + "/beatdown";
    }
  }
  if (const char* home = std::getenv("HOME")) {
    if (home[0] != '\0') {
      return std::string(home) + "/.config/beatdown";
    }
  }
  return "beatdown-config";
}

std::string ConfValue(const std::string& text, const std::string& key) {
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    line = Trim(line);
    if (line.empty() || line[0] == '#' || line[0] == ';') {
      continue;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    if (Trim(line.substr(0, eq)) != key) {
      continue;
    }
    std::string value = Trim(line.substr(eq + 1));
    if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') || (value.front() == '\'' && value.back() == '\''))) {
      value = value.substr(1, value.size() - 2);
    }
    return value;
  }
  return {};
}

std::string ReadConfFile(const std::string& path, const std::string& key) {
  std::ifstream in(path);
  if (!in) {
    return {};
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ConfValue(ss.str(), key);
}

Settings LoadSettings(std::string* error) {
  Settings settings;
  std::ifstream in(SettingsPath());
  if (!in) {
    return settings;
  }
  std::string line;
  while (std::getline(in, line)) {
    const std::string trimmed = Trim(line);
    if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
      continue;
    }
    const size_t eq = trimmed.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    ApplyKey(settings, Trim(trimmed.substr(0, eq)), Trim(trimmed.substr(eq + 1)));
  }
  if (!in.eof() && error) {
    *error = "settings were only partly read";
  }
  return settings;
}

bool SaveSettings(const Settings& settings, std::string* error) {
  const std::string dir = ConfigDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) {
    if (error) {
      *error = "could not create " + dir;
    }
    return false;
  }
  const std::string path = SettingsPath();
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      lines.push_back(line);
    }
  }
  auto replace = [&](const std::string& key, const std::string& value) {
    const std::string written = key + "=" + value;
    bool found = false;
    for (std::string& line : lines) {
      const std::string trimmed = Trim(line);
      const size_t eq = trimmed.find('=');
      if (eq == std::string::npos) {
        continue;
      }
      if (Trim(trimmed.substr(0, eq)) == key) {
        line = written;
        found = true;
      }
    }
    if (!found) {
      lines.push_back(written);
    }
  };
  replace("music_volume", std::to_string(ClampPercent(settings.music_volume)));
  replace("sfx_volume", std::to_string(ClampPercent(settings.sfx_volume)));
  replace("skip_intro", settings.skip_intro ? "1" : "0");
  replace("scale_mode", ScaleName(settings.scale_mode));
  replace("show_fps", settings.show_fps ? "1" : "0");
  replace("skirmish_difficulty", DifficultyName(settings.skirmish_difficulty));
  std::ofstream out(path, std::ios::trunc);
  if (!out) {
    if (error) {
      *error = "could not write " + path;
    }
    return false;
  }
  for (const std::string& line : lines) {
    const std::string trimmed = Trim(line);
    if (!trimmed.empty() && trimmed[0] != '#' && trimmed[0] != ';') {
      const size_t eq = trimmed.find('=');
      if (eq != std::string::npos && KnownKey(Trim(trimmed.substr(0, eq)))) {
        out << line << '\n';
        continue;
      }
    }
    out << line << '\n';
  }
  return static_cast<bool>(out);
}

}  // namespace bd
