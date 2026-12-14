#include "engine/app.hpp"
#include "engine/log.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void PrintUsage() {
  std::cerr
      << "Usage: beatdown [--data DIR] [--windowed] [--scale N|fit] [--headless] [--frames N]\n"
      << "                [--screenshot FILE] [--base 640x480|800x600] [--bindings FILE]\n"
      << "                [--viewer] [--sprite PATH] [--frame N] [--sheet FILE]\n"
      << "                [--map PATH] [--camera X,Y] [--overview FILE] [--overview-scale N]\n"
      << "                [--bench N] [--units on|off] [--demo] [--anim-time MS]\n"
      << "                [--anim-test FILE] [--anim-bank N] [--script FILE]\n"
      << "                [--sim-ticks N] [--debug-log N]\n"
      << "                [--mission NAME] [--menu-script FILE]\n"
      << "                [--skirmish-opponents N] [--skirmish-predict steady|mixed|wild]\n"
      << "                [--skirmish-difficulty easy|normal|hard] [--seed N] [--ai-player]\n"
      << "                [--debug]\n"
      << "                [--music DIR] [--movies DIR] [--audio-test FILE] [--video-test NAME]\n"
      << "\n"
      << "Point --data at a folder of Beatdown files you legally own. The folder may be\n"
      << "the game root or Program_Executable_Files. --viewer browses palettes and sprites.\n"
      << "--map draws a mission map. --units on draws the map's units. --demo cycles them.\n"
      << "--overview writes the whole play area. --anim-test writes one unit's sheet.\n"
      << "Headless: --viewer --headless --data DIR --sprite PATH --frame N --screenshot OUT\n"
      << "          --viewer --headless --data DIR --sprite PATH --frames N --sheet OUT\n"
      << "          --map PATH --units on --headless --camera X,Y --screenshot OUT\n"
      << "          --map PATH --units on --headless --overview OUT --overview-scale N\n"
      << "          --map PATH --units on --headless --bench N\n"
      << "          --mission NAME --headless --bench N\n"
      << "          --data DIR --anim-test OUT --anim-bank N --anim-time MS\n"
      << "          --map PATH --units on --headless --script FILE --screenshot OUT\n"
      << "          --map PATH --units on --headless --sim-ticks N --screenshot OUT\n"
      << "          --map PATH --headless --debug-log N --sim-ticks N\n"
      << "          --data DIR --mission NAME --headless --sim-ticks N\n"
      << "          --data DIR --mission maps/mpX.map --skirmish-opponents N --seed S --headless --sim-ticks T\n"
      << "          --data DIR --mission maps/mpX.map --skirmish-difficulty easy|normal|hard --seed S --headless --sim-ticks T\n"
      << "          --data DIR --mission maps/mpX.map --ai-player --seed S --headless --sim-ticks T\n"
      << "          --data DIR --menu-script FILE --headless\n"
      << "          --data DIR --menu-script FILE --seed S --skirmish-opponents N --skirmish-difficulty hard --headless --sim-ticks T\n"
      << "          --audio-test OUT.wav\n"
      << "          --video-test NAME --frames N --screenshot OUT.png\n";
}

bool ParseCamera(const std::string& text, int& x, int& y) {
  const size_t comma = text.find(',');
  if (comma == std::string::npos) {
    return false;
  }
  auto one = [](const std::string& part, int& out) {
    if (part.empty()) {
      return false;
    }
    char* end = nullptr;
    const long parsed = std::strtol(part.c_str(), &end, 10);
    if (end == part.c_str() || *end != '\0' || parsed > 2147483647L || parsed < -2147483647L - 1) {
      return false;
    }
    out = static_cast<int>(parsed);
    return true;
  };
  return one(text.substr(0, comma), x) && one(text.substr(comma + 1), y);
}

bool ParseScaleArg(const std::string& text, int& mode) {
  if (text == "fit" || text == "FIT") {
    mode = 0;
    return true;
  }
  if (text.empty()) {
    return false;
  }
  char* end = nullptr;
  const long parsed = std::strtol(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != '\0' || parsed < 0 || parsed > 64) {
    return false;
  }
  mode = static_cast<int>(parsed);
  return true;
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
    } else if (arg == "--scale") {
      const std::string value = need("--scale");
      if (!ParseScaleArg(value, options.scale)) {
        bd::Log("--scale needs fit or an integer from 0 to 64 (0 is fit)");
        return 2;
      }
      options.scale_set = true;
    } else if (arg == "--frames") {
      const std::string value = need("--frames");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 0) {
        bd::Log("--frames needs a non-negative integer");
        return 2;
      }
      options.frames = static_cast<int>(parsed);
    } else     if (arg == "--screenshot") {
      options.screenshot = need("--screenshot");
    } else if (arg == "--sheet") {
      options.sheet = need("--sheet");
    } else if (arg == "--sprite") {
      options.sprite = need("--sprite");
    } else if (arg == "--frame") {
      const std::string value = need("--frame");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 0) {
        bd::Log("--frame needs a non-negative integer");
        return 2;
      }
      options.frame_index = static_cast<int>(parsed);
      options.frame_set = true;
    } else if (arg == "--viewer") {
      options.viewer = true;
    } else if (arg == "--map") {
      options.map = need("--map");
    } else if (arg == "--camera") {
      if (!ParseCamera(need("--camera"), options.camera_x, options.camera_y)) {
        bd::Log("--camera must be X,Y");
        return 2;
      }
      options.camera_set = true;
    } else if (arg == "--overview") {
      options.overview = need("--overview");
    } else if (arg == "--overview-scale") {
      const std::string value = need("--overview-scale");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 1) {
        bd::Log("--overview-scale needs an integer of 1 or more");
        return 2;
      }
      options.overview_scale = static_cast<int>(parsed);
    } else if (arg == "--units") {
      const std::string value = need("--units");
      if (value == "on") {
        options.units = bd::UnitMode::On;
      } else if (value == "off") {
        options.units = bd::UnitMode::Off;
      } else {
        bd::Log("--units must be on or off");
        return 2;
      }
    } else if (arg == "--demo") {
      options.demo = true;
    } else if (arg == "--anim-test") {
      options.anim_test = need("--anim-test");
    } else if (arg == "--anim-time") {
      const std::string value = need("--anim-time");
      char* end = nullptr;
      const long long parsed = std::strtoll(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 0) {
        bd::Log("--anim-time needs a non-negative integer");
        return 2;
      }
      options.anim_time_ms = static_cast<int64_t>(parsed);
      options.anim_time_set = true;
    } else if (arg == "--anim-bank") {
      const std::string value = need("--anim-bank");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 0) {
        bd::Log("--anim-bank needs a non-negative integer");
        return 2;
      }
      options.anim_bank = static_cast<int>(parsed);
      options.anim_bank_set = true;
    } else if (arg == "--bench") {
      const std::string value = need("--bench");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 1) {
        bd::Log("--bench needs a positive integer");
        return 2;
      }
      options.bench_frames = static_cast<int>(parsed);
      options.bench_set = true;
    } else if (arg == "--base") {
      if (!ParseBase(need("--base"), options.base_w, options.base_h)) {
        bd::Log("--base must be 640x480 or 800x600");
        return 2;
      }
    } else if (arg == "--bindings") {
      options.bindings_path = need("--bindings");
    } else if (arg == "--script") {
      options.script = need("--script");
    } else if (arg == "--menu-script") {
      options.menu_script = need("--menu-script");
    } else if (arg == "--mission") {
      options.mission = need("--mission");
    } else if (arg == "--skirmish-opponents") {
      const std::string value = need("--skirmish-opponents");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 0 || parsed > 3) {
        bd::Log("--skirmish-opponents needs an integer from 0 to 3");
        return 2;
      }
      options.skirmish_opponents = static_cast<int>(parsed);
      options.skirmish_opponents_set = true;
    } else if (arg == "--skirmish-predict") {
      const std::string value = need("--skirmish-predict");
      if (value == "steady" || value == "STEADY") {
        options.skirmish_predict = 0;
      } else if (value == "mixed" || value == "MIXED") {
        options.skirmish_predict = 1;
      } else if (value == "wild" || value == "WILD") {
        options.skirmish_predict = 2;
      } else {
        bd::Log("--skirmish-predict needs steady, mixed, or wild");
        return 2;
      }
      options.skirmish_predict_set = true;
    } else if (arg == "--skirmish-difficulty") {
      const std::string value = need("--skirmish-difficulty");
      if (value == "easy" || value == "EASY") {
        options.skirmish_difficulty = 0;
      } else if (value == "normal" || value == "NORMAL") {
        options.skirmish_difficulty = 1;
      } else if (value == "hard" || value == "HARD") {
        options.skirmish_difficulty = 2;
      } else {
        bd::Log("--skirmish-difficulty needs easy, normal, or hard");
        return 2;
      }
      options.skirmish_difficulty_set = true;
    } else if (arg == "--debug") {
      options.debug = true;
    } else if (arg == "--seed") {
      const std::string value = need("--seed");
      char* end = nullptr;
      const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed > 4294967295ul) {
        bd::Log("--seed needs an integer from 0 to 4294967295");
        return 2;
      }
      options.seed = static_cast<uint32_t>(parsed);
      options.seed_set = true;
    } else if (arg == "--ai-player") {
      options.ai_player = true;
    } else if (arg == "--sim-ticks") {
      const std::string value = need("--sim-ticks");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 1) {
        bd::Log("--sim-ticks needs a positive integer");
        return 2;
      }
      options.sim_ticks = static_cast<int>(parsed);
      options.sim_set = true;
    } else if (arg == "--music") {
      options.music_dir = need("--music");
    } else if (arg == "--movies") {
      options.movies_dir = need("--movies");
    } else if (arg == "--audio-test") {
      options.audio_test = need("--audio-test");
    } else if (arg == "--video-test") {
      options.video_test = need("--video-test");
    } else if (arg == "--debug-log") {
      const std::string value = need("--debug-log");
      char* end = nullptr;
      const long parsed = std::strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || parsed < 1) {
        bd::Log("--debug-log needs a positive integer");
        return 2;
      }
      options.debug_every = static_cast<int>(parsed);
    } else {
      bd::Log("unknown argument: " + arg);
      PrintUsage();
      return 2;
    }
  }
  if (!options.audio_test.empty() && !options.video_test.empty()) {
    bd::Log("--audio-test and --video-test are separate");
    return 2;
  }
  if (!options.debug) {
    if (const char* env = std::getenv("BEATDOWN_DEBUG")) {
      if (env[0] != '\0' && std::string(env) != "0" && std::string(env) != "false" && std::string(env) != "off") {
        options.debug = true;
      }
    }
  }
  if (!options.scale_set) {
    if (const char* env = std::getenv("BEATDOWN_SCALE")) {
      if (env[0] != '\0') {
        if (!ParseScaleArg(env, options.scale)) {
          bd::Log("BEATDOWN_SCALE needs fit or an integer from 0 to 64 (0 is fit)");
          return 2;
        }
        options.scale_set = true;
      }
    }
  }
  if (options.headless && options.windowed) {
    bd::Log("headless ignores --windowed");
  }
  if ((!options.sprite.empty() || !options.sheet.empty() || options.frame_set) && !options.viewer) {
    bd::Log("--sprite, --sheet, and --frame require --viewer");
    PrintUsage();
    return 2;
  }
  if (options.viewer && (!options.map.empty() || !options.mission.empty())) {
    bd::Log("--viewer is separate from --map and --mission");
    PrintUsage();
    return 2;
  }
  if (!options.map.empty() && !options.mission.empty()) {
    bd::Log("--map and --mission are separate modes");
    PrintUsage();
    return 2;
  }
  if ((options.overview.empty() == false || options.overview_scale > 0) && options.map.empty()) {
    bd::Log("--overview and --overview-scale require --map");
    PrintUsage();
    return 2;
  }
  if (options.bench_set && options.map.empty() && options.mission.empty()) {
    bd::Log("--bench requires --map or --mission");
    PrintUsage();
    return 2;
  }
  if (options.camera_set && options.map.empty() && options.mission.empty()) {
    bd::Log("--camera requires --map or --mission");
    PrintUsage();
    return 2;
  }
  if (options.debug_every > 0 && options.map.empty() && options.mission.empty()) {
    bd::Log("--debug-log requires --map or --mission");
    PrintUsage();
    return 2;
  }
  if (options.sim_set && options.map.empty() && options.mission.empty() && options.menu_script.empty()) {
    bd::Log("--sim-ticks requires --map, --mission, or --menu-script");
    PrintUsage();
    return 2;
  }
  if ((options.units != bd::UnitMode::Auto || options.demo) && options.map.empty() && options.mission.empty()) {
    bd::Log("--units and --demo require --map or --mission");
    PrintUsage();
    return 2;
  }
  if ((options.skirmish_opponents_set || options.skirmish_predict_set || options.skirmish_difficulty_set ||
       options.ai_player || options.seed_set) &&
      options.mission.empty() && options.menu_script.empty()) {
    bd::Log("--skirmish-opponents, --skirmish-predict, --skirmish-difficulty, --seed, and --ai-player require --mission or --menu-script");
    PrintUsage();
    return 2;
  }
  if (options.anim_bank_set && options.anim_test.empty()) {
    bd::Log("--anim-bank requires --anim-test");
    PrintUsage();
    return 2;
  }
  if (options.anim_time_set && options.map.empty() && options.anim_test.empty()) {
    bd::Log("--anim-time requires --map or --anim-test");
    PrintUsage();
    return 2;
  }
  if (options.viewer && options.demo) {
    bd::Log("--viewer and --demo are separate modes");
    PrintUsage();
    return 2;
  }
  return bd::Run(options);
}
