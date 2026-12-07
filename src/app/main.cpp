#include "engine/app.hpp"
#include "engine/log.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void PrintUsage() {
  std::cerr
      << "Usage: beatdown [--data DIR] [--windowed] [--headless] [--frames N]\n"
      << "                [--screenshot FILE] [--base 640x480|800x600] [--bindings FILE]\n"
      << "\n"
      << "Point --data at a folder of Beatdown files you legally own. The engine\n"
      << "lists names only. It does not parse formats.\n";
}

bool ParseBase(const std::string& text, int& width, int& height) {
  if (text == "640x480") {
    width = 640;
    height = 480;
    return true;
  }
  if (text == "800x600") {
    width = 800;
    height = 600;
    return true;
  }
  return false;
}

} // namespace

int main(int argc, char** argv) {
  bd::Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto need = [&](const char* flag) -> const char* {
      if (i + 1 >= argc) {
        bd::Log(std::string(flag) + " needs a value");
        PrintUsage();
        std::exit(2);
      }
      return argv[++i];
    };
    if (arg == "--help" || arg == "-h") {
      PrintUsage();
      return 0;
    }
    if (arg == "--data") {
      options.data_dir = need("--data");
    } else if (arg == "--headless") {
      options.headless = true;
    } else if (arg == "--windowed") {
      options.windowed = true;
    } else if (arg == "--frames") {
      const std::string value = need("--frames");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 0) {
        bd::Log("--frames needs a non-negative integer");
        return 2;
      }
      options.frames = static_cast<int>(parsed);
    } else if (arg == "--screenshot") {
      options.screenshot = need("--screenshot");
    } else if (arg == "--base") {
      if (!ParseBase(need("--base"), options.base_w, options.base_h)) {
        bd::Log("--base must be 640x480 or 800x600");
        return 2;
      }
    } else if (arg == "--bindings") {
      options.bindings_path = need("--bindings");
    } else {
      bd::Log("unknown argument: " + arg);
      PrintUsage();
      return 2;
    }
  }
  if (options.headless && options.windowed) {
    bd::Log("headless ignores --windowed");
  }
  return bd::Run(options);
}
