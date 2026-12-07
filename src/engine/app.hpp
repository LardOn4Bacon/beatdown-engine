#pragma once

#include <string>

namespace bd {

struct Options {
  std::string data_dir;
  std::string screenshot;
  std::string sheet;
  std::string sprite;
  std::string map;
  std::string overview;
  std::string bindings_path;
  bool headless = false;
  bool windowed = false;
  bool viewer = false;
  bool frame_set = false;
  bool camera_set = false;
  bool bench_set = false;
  int frames = 0;
  int frame_index = 0;
  int camera_x = 0;
  int camera_y = 0;
  int overview_scale = 0;
  int bench_frames = 0;
  int base_w = 640;
  int base_h = 480;
};

int Run(const Options& options);

} // namespace bd
