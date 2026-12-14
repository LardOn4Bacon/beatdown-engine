#pragma once

#include <cstdint>
#include <string>

namespace bd {

enum class UnitMode { Auto, On, Off };

struct Options {
  std::string data_dir;
  std::string screenshot;
  std::string sheet;
  std::string sprite;
  std::string map;
  std::string overview;
  std::string bindings_path;
  std::string anim_test;
  std::string script;
  std::string menu_script;
  std::string mission;
  // Single-device skirmish. opponents -1 means "not set" (use the map, or the menu).
  bool skirmish_opponents_set = false;
  int skirmish_opponents = -1;
  bool skirmish_ai_set = false;
  int skirmish_ai = 1;
  bool seed_set = false;
  uint32_t seed = 1;
  bool autoplay = false;
  std::string music_dir;
  std::string movies_dir;
  std::string audio_test;
  std::string video_test;
  bool headless = false;
  bool sim_set = false;
  int sim_ticks = 0;
  int debug_every = 0;
  bool windowed = false;
  // --scale / BEATDOWN_SCALE. 0 is fit. Unset keeps the saved scale mode.
  bool scale_set = false;
  int scale = 0;
  bool viewer = false;
  bool frame_set = false;
  bool camera_set = false;
  bool bench_set = false;
  bool demo = false;
  bool anim_time_set = false;
  bool anim_bank_set = false;
  UnitMode units = UnitMode::Auto;
  int frames = 0;
  int frame_index = 0;
  int camera_x = 0;
  int camera_y = 0;
  int overview_scale = 0;
  int bench_frames = 0;
  int anim_bank = 0;
  int64_t anim_time_ms = 0;
  int base_w = 640;
  int base_h = 480;
};

int Run(const Options& options);

} // namespace bd
