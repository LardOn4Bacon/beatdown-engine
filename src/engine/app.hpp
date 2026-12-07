#pragma once

#include <string>

namespace bd {

struct Options {
  std::string data_dir;
  std::string screenshot;
  std::string bindings_path;
  bool headless = false;
  bool windowed = false;
  int frames = 0;
  int base_w = 640;
  int base_h = 480;
};

int Run(const Options& options);

} // namespace bd
