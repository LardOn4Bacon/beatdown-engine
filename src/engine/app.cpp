#include "engine/app.hpp"

#include "engine/campaign.hpp"
#include "engine/datadir.hpp"
#include "engine/input.hpp"
#include "engine/log.hpp"
#include "engine/mapview.hpp"
#include "engine/mixer.hpp"
#include "engine/music.hpp"
#include "engine/pattern.hpp"
#include "engine/png.hpp"
#include "engine/scale.hpp"
#include "engine/script.hpp"
#include "engine/settings.hpp"
#include "engine/sfx.hpp"
#include "engine/shell.hpp"
#include "engine/smk.hpp"
#include "engine/viewer.hpp"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <unistd.h>
#include <vector>

namespace bd {
namespace {

std::optional<std::string> ExeDir() {
  char buf[4096];
  const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n <= 0) {
    return std::nullopt;
  }
  buf[n] = '\0';
  return std::filesystem::path(buf).parent_path().string();
}

std::string CaseFoldDirectory(const std::string& raw, const std::string& data_root) {
  if (raw.empty()) {
    return raw;
  }
  std::error_code ec;
  if (std::filesystem::is_directory(raw, ec) && !ec) {
    return raw;
  }
  if (std::filesystem::path(raw).is_absolute()) {
    return raw;
  }
  auto under = [](const std::string& base, const std::string& relative) -> std::string {
    if (base.empty()) {
      return {};
    }
    const ResolvedPath hit = ResolveDataFile(base, relative);
    if (!hit.error.empty()) {
      return {};
    }
    std::error_code dir_ec;
    if (std::filesystem::is_directory(hit.path, dir_ec) && !dir_ec) {
      return hit.path;
    }
    return {};
  };
  if (const std::string hit = under(data_root, raw); !hit.empty()) {
    return hit;
  }
  if (const std::string hit = under(".", raw); !hit.empty()) {
    return hit;
  }
  return raw;
}

std::string ResolveMusicDir(const Options& options, const std::string& data_root) {
  std::string raw;
  if (!options.music_dir.empty()) {
    raw = options.music_dir;
  } else if (const char* env = std::getenv("BEATDOWN_MUSIC")) {
    if (env[0] != '\0') {
      raw = env;
    }
  }
  if (raw.empty()) {
    raw = ReadConfFile("beatdown.conf", "music");
  }
  if (raw.empty()) {
    if (const std::optional<std::string> exe = ExeDir()) {
      raw = ReadConfFile(*exe + "/beatdown.conf", "music");
    }
  }
  if (raw.empty()) {
    raw = ReadConfFile(ConfigDir() + "/settings.cfg", "music");
  }
  return CaseFoldDirectory(raw, data_root);
}

std::string ResolveMoviesDir(const Options& options, const std::string& data_root) {
  std::string raw;
  if (!options.movies_dir.empty()) {
    raw = options.movies_dir;
  } else if (const char* env = std::getenv("BEATDOWN_MOVIES")) {
    if (env[0] != '\0') {
      raw = env;
    }
  }
  if (raw.empty()) {
    raw = ReadConfFile("beatdown.conf", "movies");
  }
  if (raw.empty()) {
    if (const std::optional<std::string> exe = ExeDir()) {
      raw = ReadConfFile(*exe + "/beatdown.conf", "movies");
    }
  }
  if (raw.empty()) {
    raw = ReadConfFile(ConfigDir() + "/settings.cfg", "movies");
  }
  return CaseFoldDirectory(raw, data_root);
}

struct AudioOut {
  Mixer* mixer = nullptr;
  int cam_x = 0;
  int cam_y = 0;
  int base_w = 640;
};

void CueMixer(void* user, SfxId id, bool positional, int tile_x, int tile_y) {
  auto* audio = static_cast<AudioOut*>(user);
  if (audio == nullptr || audio->mixer == nullptr) {
    return;
  }
  if (!positional) {
    audio->mixer->PlaySfx(id);
    return;
  }
  const PanVolume pan = PositionalPan(tile_x, tile_y, audio->cam_x, audio->cam_y, audio->base_w);
  if (!pan.play) {
    return;
  }
  audio->mixer->PlaySfx(id, static_cast<float>(pan.left), static_cast<float>(pan.right), false);
}

std::string MovieInDir(const std::string& directory, const char* name) {
  if (directory.empty() || name == nullptr) {
    return {};
  }
  const ResolvedPath hit = FindFileInDir(directory, name);
  if (!hit.error.empty()) {
    return {};
  }
  return hit.path;
}

std::string FindMovie(const std::string& root, const std::string& movies_dir, const char* name) {
  if (name == nullptr) {
    return {};
  }
  if (const std::string direct = MovieInDir(movies_dir, name); !direct.empty()) {
    return direct;
  }
  if (root.empty()) {
    return {};
  }
  const ResolvedPath vidiwell = FindNamedDir(root, "VIDIWELL");
  if (vidiwell.error.empty()) {
    if (const std::string there = MovieInDir(vidiwell.path, name); !there.empty()) {
      return there;
    }
  }
  const DataDirList found = FindFilesNamed(root, name);
  if (!found.error.empty() || found.files.empty()) {
    return {};
  }
  const ResolvedPath hit = ResolveDataFile(root, found.files[0]);
  if (!hit.error.empty()) {
    return {};
  }
  return hit.path;
}

std::string StartMovie(SmackerMovie& video, Mixer& mixer, const std::string& path) {
  const std::string opened = video.Open(path);
  if (!opened.empty()) {
    return opened;
  }
  bool done = false;
  const std::string decoded = video.Next(&done);
  if (!decoded.empty() || done || video.rgba().empty()) {
    video.Close();
    return decoded.empty() ? "smacker file has no frames: " + path : decoded;
  }
  if (!video.audio().empty() && video.audio_channels() > 0) {
    const int frames = static_cast<int>(video.audio().size() / static_cast<size_t>(video.audio_channels()));
    mixer.PushStream(video.audio().data(), frames, video.audio_rate(), video.audio_channels());
  }
  mixer.SetMusicPaused(true);
  Log("video: " + path + " " + std::to_string(video.width()) + "x" + std::to_string(video.height()));
  return {};
}

void LogFrameBench(const std::vector<double>& samples) {
  if (samples.empty()) {
    return;
  }
  double sum = 0;
  for (double sample : samples) {
    sum += sample;
  }
  std::vector<double> ordered = samples;
  std::sort(ordered.begin(), ordered.end());
  int index = static_cast<int>(std::ceil(ordered.size() * 0.95)) - 1;
  if (index < 0) {
    index = 0;
  }
  if (index >= static_cast<int>(ordered.size())) {
    index = static_cast<int>(ordered.size()) - 1;
  }
  char text[128];
  std::snprintf(text, sizeof text, "frame bench frames=%d avg=%.2f ms p95=%.2f ms", static_cast<int>(samples.size()),
                sum / static_cast<double>(samples.size()), ordered[static_cast<size_t>(index)]);
  Log(text);
}

std::string LoadBindingsText(const Options& options, std::string* used_path) {
  if (!options.bindings_path.empty()) {
    std::ifstream in(options.bindings_path);
    if (!in) {
      Log("bindings file not found: " + options.bindings_path);
      return {};
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    if (used_path) {
      *used_path = options.bindings_path;
    }
    return ss.str();
  }
  std::vector<std::string> candidates;
  if (const auto dir = ExeDir()) {
    candidates.push_back(*dir + "/config/bindings.cfg");
    candidates.push_back(*dir + "/bindings.cfg");
  }
  candidates.push_back("config/bindings.cfg");
  candidates.push_back("bindings.cfg");
  for (const std::string& path : candidates) {
    std::ifstream in(path);
    if (!in) {
      continue;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    if (used_path) {
      *used_path = path;
    }
    return ss.str();
  }
  if (used_path) {
    used_path->clear();
  }
  return std::string(DefaultBindingsText());
}

void Navigate(Osk& osk, float axis_x, float axis_y, const FrameInput& input, float dt, float& hold, int& last_dx,
              int& last_dy) {
  int dx = 0;
  int dy = 0;
  if (input.Down(Action::CameraRight) || axis_x > 0.5f) {
    dx = 1;
  } else if (input.Down(Action::CameraLeft) || axis_x < -0.5f) {
    dx = -1;
  }
  if (input.Down(Action::CameraDown) || axis_y > 0.5f) {
    dy = 1;
  } else if (input.Down(Action::CameraUp) || axis_y < -0.5f) {
    dy = -1;
  }
  if (dx == 0 && dy == 0) {
    hold = 0.f;
    last_dx = 0;
    last_dy = 0;
    return;
  }
  if (dx != last_dx || dy != last_dy) {
    if (dx != 0) {
      osk.Move(dx, 0);
    }
    if (dy != 0) {
      osk.Move(0, dy);
    }
    last_dx = dx;
    last_dy = dy;
    hold = 0.f;
    return;
  }
  hold += dt;
  if (hold >= 0.18f) {
    if (dx != 0) {
      osk.Move(dx, 0);
    }
    if (dy != 0) {
      osk.Move(0, dy);
    }
    hold = 0.f;
  }
}

struct HoldAxis {
  int dir = 0;
  float held = 0.f;

  bool Fire(int next, float dt) {
    if (next == 0) {
      dir = 0;
      held = 0.f;
      return false;
    }
    if (next != dir) {
      dir = next;
      held = 0.f;
      return true;
    }
    held += dt;
    if (held >= 0.18f) {
      held = 0.f;
      return true;
    }
    return false;
  }
};

void LogLines(const std::string& block) {
  size_t at = 0;
  while (at < block.size()) {
    size_t end = block.find('\n', at);
    if (end == std::string::npos) {
      end = block.size();
    }
    const std::string line = block.substr(at, end - at);
    if (!line.empty()) {
      Log(line);
    }
    if (end >= block.size()) {
      break;
    }
    at = end + 1;
  }
}

int AxisDir(bool negative, bool positive) {
  if (positive) {
    return 1;
  }
  if (negative) {
    return -1;
  }
  return 0;
}

struct SdlSession {
  bool ok = false;
  ~SdlSession() {
    if (ok) {
      SDL_Quit();
    }
  }
};

} // namespace

std::string DataPayload(const Options& options) {
  if (options.data_dir.empty()) {
    return {};
  }
  const DataRoot root = ResolveDataRoot(options.data_dir);
  if (!root.error.empty()) {
    return {};
  }
  return root.path;
}

int Run(const Options& options) {
  if (!options.audio_test.empty()) {
    const std::string error =
        WriteAudioTest(options.audio_test, ResolveMusicDir(options, DataPayload(options)));
    if (!error.empty()) {
      Log(error);
      return 1;
    }
    Log("audio-test: " + options.audio_test);
    return 0;
  }
  if (!options.video_test.empty()) {
    std::string movie = options.video_test;
    std::error_code movie_ec;
    if (!std::filesystem::is_regular_file(movie, movie_ec) || movie_ec) {
      const std::string root = DataPayload(options);
      if (!root.empty()) {
        const ResolvedPath direct = ResolveDataFile(root, movie);
        std::error_code direct_ec;
        if (direct.error.empty() && std::filesystem::is_regular_file(direct.path, direct_ec) && !direct_ec) {
          movie = direct.path;
        }
      }
      if (!std::filesystem::is_regular_file(movie, movie_ec) || movie_ec) {
        const std::string base = std::filesystem::path(movie).filename().string();
        const std::string movies = ResolveMoviesDir(options, root);
        std::string found = FindMovie(root, movies, base.c_str());
        if (found.empty() && base.find('.') == std::string::npos) {
          found = FindMovie(root, movies, (base + ".SMK").c_str());
        }
        if (found.empty()) {
          Log("video-test: " + options.video_test + " was not found");
          return 1;
        }
        movie = found;
      }
    }
    const int frames = options.frames > 0 ? options.frames : 1;
    const std::string error = WriteVideoTest(movie, frames, options.screenshot);
    if (!error.empty()) {
      Log(error);
      return 1;
    }
    Log("video-test: " + options.video_test + " frames=" + std::to_string(frames));
    return 0;
  }

  std::string payload;
  if (!options.data_dir.empty()) {
    const DataRoot root = ResolveDataRoot(options.data_dir);
    if (!root.error.empty()) {
      Log(root.error);
      return 1;
    }
    payload = root.path;
    if (payload != options.data_dir) {
      Log("payload: " + payload);
    }
    const DataDirList listing = ListDataDir(payload);
    if (!listing.error.empty()) {
      Log(listing.error);
      return 1;
    }
    Log("data: " + payload + " (" + std::to_string(listing.files.size()) + " files)");
    for (const std::string& file : listing.files) {
      Log("  " + file);
    }
  }

  Viewer viewer;
  bool viewer_loaded = false;
  auto load_viewer = [&]() -> bool {
    if (viewer_loaded) {
      return true;
    }
    if (!payload.empty()) {
      const std::string data_error = viewer.SetData(payload);
      if (!data_error.empty()) {
        Log(data_error);
        return false;
      }
      for (const std::string& note : viewer.notes()) {
        Log("palette: " + note);
      }
    }
    viewer_loaded = true;
    return true;
  };
  if (options.viewer) {
    if (!load_viewer()) {
      return 1;
    }
    const std::string select_error =
        viewer.Select(options.sprite, options.frame_index, options.frame_set, options.headless);
    if (!select_error.empty()) {
      Log(select_error);
      return 1;
    }
    viewer.open = true;
    Log("viewer: d-pad frame and sprite, shoulders file, A play, X/Y palette, B back, paddle or shift skips 10");
  }

  MapSession maps;
  if (options.units == UnitMode::On) {
    maps.units.draw = true;
    maps.units.required = true;
  } else if (options.units == UnitMode::Off) {
    maps.units.draw = false;
    maps.units.required = false;
  } else {
    maps.units.draw = true;
    maps.units.required = false;
  }
  maps.units.demo = options.demo;
  if (!payload.empty()) {
    const std::string map_root_error = maps.SetRoot(payload);
    if (!map_root_error.empty()) {
      Log(map_root_error);
      return 1;
    }
  }
  if (!options.anim_test.empty()) {
    if (payload.empty()) {
      Log("--anim-test needs --data");
      return 1;
    }
    UnitLayer anim_layer;
    const UnitLoad anim_load = LoadUnitLayer(anim_layer, "", payload);
    if (anim_load.missing) {
      Log("unit sprites not found: alforno.23, blood.csp, bloodspt.csp, molotov.csp");
      return 1;
    }
    if (!anim_load.error.empty()) {
      Log(anim_load.error);
      return 1;
    }
    const Result<AnimSheet> anim_sheet = RenderAnimSheet(anim_layer, options.anim_bank, options.anim_time_ms);
    if (!anim_sheet ||
        !WritePng(options.anim_test, anim_sheet.value.width, anim_sheet.value.height, anim_sheet.value.pixels.data())) {
      Log("anim-test failed: " + (anim_sheet ? options.anim_test : anim_sheet.error));
      return 1;
    }
    Log("anim-test: " + options.anim_test + " " + std::to_string(anim_sheet.value.width) + "x" +
        std::to_string(anim_sheet.value.height) + " " + anim_sheet.value.label);
  }
  Shell shell;
  shell.Attach(payload);
  shell.SetDebug(options.debug);
  if (options.scale_set) {
    shell.SetScaleMode(options.scale);
    Log(std::string("scale override ") + (options.scale <= 0 ? "fit" : std::to_string(options.scale) + "x"));
  }
  maps.show_fps = shell.show_fps();
  MissionWatch watch;
  bool watching = false;
  LogLines(shell.DrainLog());
  auto arm_map = [&](const std::string& path, PlayKind kind, int mission, bool grade, int opponents, int predict,
                     int difficulty) {
    shell.Arm(kind, mission, path);
    watching = false;
    if (grade) {
      watch.Reset(maps.renderer().map(), path);
      LogLines(watch.load_log());
      watching = true;
      if (kind == PlayKind::Skirmish) {
        // docs/rules/skirmish-setup.md sections 3-5. Computer opponents are the
        // deviation in docs/engine/skirmish-ai.md. --seed fixes the session seed;
        // otherwise it comes from the clock and is logged.
        SkirmishRequest req;
        req.opponents = options.skirmish_opponents_set ? options.skirmish_opponents : opponents;
        req.predict = options.skirmish_predict_set ? options.skirmish_predict : predict;
        req.difficulty = options.skirmish_difficulty_set ? options.skirmish_difficulty : difficulty;
        req.ai_player = options.ai_player;
        req.seed = options.seed_set ? options.seed : SkirmishSeedFromClock();
        const SkirmishSetup setup = PlanSkirmish(maps.renderer().map(), req);
        maps.BeginSkirmish(setup);
        watch.UseSkirmish(setup.sides, setup.must_kill, setup.rewrite_must_kill);
        LogLines(setup.log);
        Log("skirmish seed=" + std::to_string(setup.seed));
      } else if (options.skirmish_opponents_set || options.skirmish_predict_set || options.skirmish_difficulty_set ||
                 options.ai_player || options.seed_set) {
        Log("skirmish options ignored: not an mp map");
      }
    }
    if (options.debug_every > 0) {
      maps.SetDebugEvery(options.debug_every);
    }
  };

  if (!options.map.empty()) {
    const std::string map_error =
        maps.OpenPath(options.map, options.base_w, options.base_h, options.camera_set,
                      MapCamera{options.camera_x, options.camera_y});
    if (!map_error.empty()) {
      Log(map_error);
      return 1;
    }
    arm_map(options.map, PlayKind::Direct, 0, false, -1, 1, 1);
  }
  if (!options.mission.empty()) {
    if (payload.empty()) {
      Log("--mission needs --data");
      return 1;
    }
    const ShellCommand mission = shell.ResolveMission(options.mission);
    if (mission.kind != ShellCommand::Kind::StartMission || mission.path.empty() || mission.path == kCampaignMiss) {
      Log("mission not found: " + options.mission);
      LogLines(shell.DrainLog());
      return 1;
    }
    const std::string map_error =
        maps.OpenPath(mission.path, options.base_w, options.base_h, options.camera_set,
                      MapCamera{options.camera_x, options.camera_y});
    if (!map_error.empty()) {
      Log(map_error);
      return 1;
    }
    const PlayKind kind = mission.mission > 0 && !mission.multiplayer
                              ? PlayKind::Campaign
                              : (mission.multiplayer ? PlayKind::Skirmish : PlayKind::Direct);
    const int number = kind == PlayKind::Campaign ? mission.mission : 0;
    arm_map(mission.path, kind, number, true, -1, 1, 1);
  }
  if (options.viewer || maps.active) {
    shell.screen = ShellScreen::Hidden;
  } else {
    shell.Show(ShellScreen::Main);
    LogLines(shell.DrainLog());
  }

  int code = 0;
  if (options.viewer && !options.sheet.empty()) {
    const Result<RgbaImage> sheet = viewer.RenderSheet(options.frames);
    if (!sheet || !WritePng(options.sheet, sheet.value.width, sheet.value.height, sheet.value.pixels.data())) {
      Log("sheet failed: " + (sheet ? options.sheet : sheet.error));
      code = 1;
    } else {
      Log("sheet: " + options.sheet + " " + std::to_string(sheet.value.width) + "x" +
          std::to_string(sheet.value.height));
    }
  }
  if (!options.overview.empty()) {
    if (!maps.renderer().loaded()) {
      Log("overview needs a map");
      return 1;
    }
    const Result<MapImage> overview = maps.renderer().Overview(options.overview_scale, 4096, 0);
    if (!overview || !WritePng(options.overview, overview.value.width, overview.value.height, overview.value.pixels.data())) {
      Log("overview failed: " + (overview ? options.overview : overview.error));
      return 1;
    }
    Log("overview: " + options.overview + " " + std::to_string(overview.value.width) + "x" +
        std::to_string(overview.value.height));
  }
  if (options.bench_set) {
    if (!maps.renderer().loaded()) {
      Log("bench needs a map or a mission");
      return 1;
    }
    BenchStats stats;
    const std::string bench_error = maps.renderer().Bench(options.bench_frames, options.base_w, options.base_h, stats);
    if (!bench_error.empty()) {
      Log(bench_error);
      return 1;
    }
    Log(BenchLine(stats));
    const PathBenchStats paths = maps.renderer().PathBench(options.bench_frames);
    Log("path bench units=" + std::to_string(paths.units) + " reached=" + std::to_string(paths.reached) + " " +
        std::to_string(paths.ms) + "ms");
    const FightBenchStats fight = maps.CombatBench(options.bench_frames);
    Log("combat bench ticks=" + std::to_string(fight.ticks) + " ai=" + std::to_string(fight.ai) + " " +
        std::to_string(fight.ms) + "ms");
  }
  const bool batch_only = (options.bench_set || !options.overview.empty() || !options.anim_test.empty()) &&
                           options.screenshot.empty() && options.frames <= 0 && options.headless;
  if (batch_only) {
    return code;
  }

  std::string bindings_path;
  const std::string bindings_text = LoadBindingsText(options, &bindings_path);
  if (!options.bindings_path.empty() && bindings_text.empty()) {
    return 1;
  }
  std::vector<std::string> warnings;
  const Bindings bindings = ParseBindings(bindings_text, &warnings);
  for (const std::string& warning : warnings) {
    Log("bindings: " + warning);
  }
  if (bindings_path.empty()) {
    Log("bindings: built-in defaults");
  } else {
    Log("bindings: " + bindings_path);
  }

  if (options.headless) {
    // SDL reads the process environment before hints. A packaged launch
    // exports SDL_VIDEODRIVER=wayland,x11, which would open a real window
    // and play audio. Overwrite both drivers before SDL_Init.
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    Log("headless: forcing SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy");
  } else {
    // Gamescope Game Mode sets GAMESCOPE_WAYLAND_DISPLAY. Steam sets
    // SteamAppId. Neither should abort startup. If Gamescope named a
    // Wayland socket and WAYLAND_DISPLAY is empty, use that socket.
    const char* gamescope = std::getenv("GAMESCOPE_WAYLAND_DISPLAY");
    const char* wayland = std::getenv("WAYLAND_DISPLAY");
    if (gamescope != nullptr && gamescope[0] != '\0') {
      Log(std::string("gamescope: GAMESCOPE_WAYLAND_DISPLAY=") + gamescope);
      if (wayland == nullptr || wayland[0] == '\0') {
        SDL_setenv("WAYLAND_DISPLAY", gamescope, 1);
        Log("gamescope: WAYLAND_DISPLAY set from GAMESCOPE_WAYLAND_DISPLAY");
      }
    }
    const char* steam_app = std::getenv("SteamAppId");
    if (steam_app != nullptr && steam_app[0] != '\0') {
      Log(std::string("steam: SteamAppId=") + steam_app);
    }
  }

  // KDE at 1.5x reports the 1920x1080 panel as a 1280x720 desktop. SDL 2.32
  // (the bundled build) already implements Wayland fractional scale:
  // SDL_WINDOW_ALLOW_HIGHDPI makes the backbuffer the physical size, and
  // SDL_GetWindowSize stays in logical points. SDL_HINT_VIDEO_WAYLAND_SCALE_TO_DISPLAY
  // is not in SDL 2.32. It is an SDL3 / sdl2-compat hint that, when set to 1,
  // hides the compositor scale from DPI-aware clients. 0 keeps that scale
  // visible on sdl2-compat. Real SDL 2.32 ignores the unknown hint.
  // libdecor stays allowed so a --windowed session on a compositor without
  // server-side decorations still gets a frame. Fullscreen does not use it.
  SDL_SetHint("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY", "0");
#ifdef SDL_HINT_VIDEO_WAYLAND_ALLOW_LIBDECOR
  SDL_SetHint(SDL_HINT_VIDEO_WAYLAND_ALLOW_LIBDECOR, "1");
#else
  SDL_SetHint("SDL_VIDEO_WAYLAND_ALLOW_LIBDECOR", "1");
#endif
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

  SdlSession session;
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO) != 0) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
      Log(std::string("SDL_Init failed: ") + SDL_GetError());
      return 1;
    }
    Log(std::string("audio init failed, continuing without a device: ") + SDL_GetError());
  }
  session.ok = true;
  Log(std::string("video driver: ") + SDL_GetCurrentVideoDriver());
  if (options.headless) {
    const char* audio_driver = SDL_GetCurrentAudioDriver();
    Log(std::string("audio driver: ") + (audio_driver != nullptr ? audio_driver : "none"));
  }

  int window_w = options.base_w;
  int window_h = options.base_h;
  Uint32 window_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI;
  if (options.headless) {
    window_w = options.base_w;
    window_h = options.base_h;
  } else if (options.windowed) {
    window_w = options.base_w * 2;
    window_h = options.base_h * 2;
  } else {
    window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    window_w = 1920;
    window_h = 1080;
  }

  SDL_Window* window = SDL_CreateWindow("Beatdown", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, window_w,
                                        window_h, window_flags);
  if (!window) {
    Log(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    return 1;
  }

  Uint32 renderer_flags = options.headless ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_ACCELERATED;
  if (!options.headless && options.frames == 0) {
    renderer_flags |= SDL_RENDERER_PRESENTVSYNC;
  }
  SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, renderer_flags);
  if (!renderer && !options.headless) {
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
  }
  if (!renderer) {
    Log(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
    SDL_DestroyWindow(window);
    return 1;
  }

  SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                           options.base_w, options.base_h);
  if (!texture) {
    Log(std::string("SDL_CreateTexture failed: ") + SDL_GetError());
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    return 1;
  }
  if (SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest) != 0) {
    Log(std::string("nearest scale mode not set: ") + SDL_GetError());
  }
  SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);

  SDL_DisplayMode desktop{};
  if (SDL_GetDesktopDisplayMode(0, &desktop) == 0) {
    Log("desktop mode: " + std::to_string(desktop.w) + "x" + std::to_string(desktop.h) + " " +
        std::to_string(desktop.refresh_rate) + "Hz");
  }

  Script script;
  bool scripted = false;
  Script menu_script;
  bool menu_scripted = false;
  if (!options.script.empty()) {
    std::ifstream script_in(options.script);
    if (!script_in) {
      Log("script file not found: " + options.script);
      return 1;
    }
    std::ostringstream script_text;
    script_text << script_in.rdbuf();
    auto parsed = Script::Parse(script_text.str());
    if (!parsed) {
      Log(parsed.error);
      return 1;
    }
    script = std::move(parsed.value);
    scripted = true;
    Log("script: " + options.script + " events " + std::to_string(script.event_count()) + " end " +
        std::to_string(script.end_ms()) + "ms");
  }
  if (!options.menu_script.empty()) {
    std::ifstream menu_in(options.menu_script);
    if (!menu_in) {
      Log("menu script file not found: " + options.menu_script);
      return 1;
    }
    std::ostringstream menu_text;
    menu_text << menu_in.rdbuf();
    auto parsed_menu = Script::Parse(menu_text.str());
    if (!parsed_menu) {
      Log(parsed_menu.error);
      return 1;
    }
    menu_script = std::move(parsed_menu.value);
    menu_scripted = true;
    Log("menu script: " + options.menu_script + " events " + std::to_string(menu_script.event_count()) + " end " +
        std::to_string(menu_script.end_ms()) + "ms");
  }
  // kill is a test verb. It is not a player order and is refused outside a
  // headless --script run. A menu script is not that channel.
  if (menu_scripted && menu_script.has_kill()) {
    Log("kill is only valid with --headless and --script");
    return 1;
  }
  if (scripted && script.has_kill() && !options.headless) {
    Log("kill is only valid with --headless and --script");
    return 1;
  }

  Framebuffer fb(options.base_w, options.base_h);
  Input input(bindings, options.base_w, options.base_h);
  Osk osk;
  MenuView menu;
  int cycle = 0;
  int group = 0;
  bool dragging = false;
  bool boxing = false;
  int anchor_x = 0;
  int anchor_y = 0;
  float nav_hold = 0.f;
  int nav_dx = 0;
  int nav_dy = 0;
  HoldAxis file_axis;
  HoldAxis sprite_axis;
  HoldAxis frame_axis;
  HoldAxis list_axis;
  int logged_window_w = -1;
  int logged_window_h = -1;
  int logged_drawable_w = -1;
  int logged_drawable_h = -1;
  int logged_scale = -1;
  int logged_mode = -2;
  double render_ms = 0;
  int64_t map_time_ms = options.anim_time_set ? options.anim_time_ms : 0;

  int frame_limit = options.frames;
  if (options.headless && frame_limit <= 0) {
    frame_limit = 1;
  }
  int64_t script_clock = 0;
  auto extend_script = [&](const Script& played) {
    const int script_frames = static_cast<int>(played.end_ms() / kSimTickMs) + 1;
    if (script_frames > frame_limit) {
      frame_limit = script_frames;
    }
  };
  if (scripted) {
    extend_script(script);
  }
  if (menu_scripted) {
    extend_script(menu_script);
  }
  if (options.sim_set) {
    frame_limit = options.sim_ticks;
  }
  if (maps.active && options.debug_every > 0) {
    maps.SetDebugEvery(options.debug_every);
  }

  using clock = std::chrono::steady_clock;
  const std::string music_dir = ResolveMusicDir(options, payload);
  const std::string movies_dir = ResolveMoviesDir(options, payload);
  Mixer mixer;
  AudioDevice audio_out;
  const std::string audio_error = audio_out.Open(mixer);
  if (!audio_error.empty()) {
    Log(audio_error + " (missing audio is not fatal)");
  }
  AudioOut audio_hub;
  audio_hub.mixer = &mixer;
  audio_hub.base_w = options.base_w;
  maps.SetSfx(&CueMixer, &audio_hub);
  MusicSession music;
  if (!music_dir.empty()) {
    music.Open(music_dir);
  }
  if (!payload.empty()) {
    LoadSoundBank(payload, mixer);
  }
  SmackerMovie video;
  // A headless script or mission must not play startup movies. Decoding one
  // spends frames before the sim and the script clock, so the same script
  // diverges when VIDIWELL is present.
  const bool skip_startup = shell.skip_intro() || options.viewer || maps.active ||
                            (options.headless && (!options.script.empty() || !options.mission.empty()));
  int intro_step = skip_startup ? kStartupMovieCount : 0;
  int intro_on = -1;
  bool intro_music = false;
  bool ending_tried = false;
  bool result_music = false;
  bool mission_music = false;
  bool music_key = false;
  bool menu_held = false;
  ShellScreen heard_screen = ShellScreen::Hidden;
  double video_us = 0;
  if (shell.skip_intro() && !options.headless) {
    Log("intro skipped");
  }
  std::vector<double> frame_samples;
  auto previous = clock::now();
  double fps = 0;
  double frame_ms = 0;
  int frame = 0;
  bool quit = false;
  bool name_osk = false;
  bool input_test_logged = false;

  while (!quit) {
    const auto now = clock::now();
    double dt = std::chrono::duration<double>(now - previous).count();
    previous = now;
    if (scripted || menu_scripted || options.sim_set) {
      dt = static_cast<double>(kSimTickMs) / 1000.0;
    } else if (dt > 0.25) {
      dt = 0.25;
    }
    if (frame > 0 && dt > 0) {
      frame_ms = dt * 1000.0;
      fps = 1.0 / dt;
    }

    int window_pixels_w = 0;
    int window_pixels_h = 0;
    SDL_GetWindowSize(window, &window_pixels_w, &window_pixels_h);
    int renderer_w = 0;
    int renderer_h = 0;
    const bool have_renderer =
        SDL_GetRendererOutputSize(renderer, &renderer_w, &renderer_h) == 0 && renderer_w > 0 && renderer_h > 0;
    int gl_w = 0;
    int gl_h = 0;
    SDL_GL_GetDrawableSize(window, &gl_w, &gl_h);
    int drawable_w = window_pixels_w;
    int drawable_h = window_pixels_h;
    if (gl_w > 0 && gl_h > 0 && (!have_renderer || gl_w > renderer_w || gl_h > renderer_h)) {
      // The renderer can report the logical window until the high-DPI
      // backbuffer is in use. The GL drawable is the physical size.
      drawable_w = gl_w;
      drawable_h = gl_h;
    } else if (have_renderer) {
      drawable_w = renderer_w;
      drawable_h = renderer_h;
    }
    const int scale_mode = shell.scale_mode();
    const ScaleResult scale = ScaleForMode(drawable_w, drawable_h, options.base_w, options.base_h, scale_mode);
    if (window_pixels_w != logged_window_w || window_pixels_h != logged_window_h || drawable_w != logged_drawable_w ||
        drawable_h != logged_drawable_h || scale.scale != logged_scale || scale_mode != logged_mode) {
      std::string mode_text = scale_mode <= 0 ? "fit" : std::to_string(scale_mode);
      if (scale_mode > 0 && scale.scale != scale_mode) {
        mode_text += " clamped";
      }
      Log("logical " + std::to_string(options.base_w) + "x" + std::to_string(options.base_h) + " window " +
          std::to_string(window_pixels_w) + "x" + std::to_string(window_pixels_h) + " drawable " +
          std::to_string(drawable_w) + "x" + std::to_string(drawable_h) + " scale " + std::to_string(scale.scale) +
          " mode " + mode_text + " dest " + std::to_string(scale.w) + "x" + std::to_string(scale.h) + " at " +
          std::to_string(scale.x) + "," + std::to_string(scale.y) + " nearest");
      logged_window_w = window_pixels_w;
      logged_window_h = window_pixels_h;
      logged_drawable_w = drawable_w;
      logged_drawable_h = drawable_h;
      logged_scale = scale.scale;
      logged_mode = scale_mode;
    }
    ViewTransform view_transform;
    view_transform.window_w = window_pixels_w;
    view_transform.window_h = window_pixels_h;
    view_transform.drawable_w = drawable_w;
    view_transform.drawable_h = drawable_h;
    view_transform.dest = scale;
    input.SetView(view_transform);

    SDL_Event event;
    bool skip_key = false;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_QUIT) {
        quit = true;
      }
      if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_c && event.key.repeat == 0) {
        music_key = true;
      }
      // audio-video.md 4.4: '.' skips the current movie, Esc quits the player.
      // Space does nothing while pause is disabled, and a click does not skip.
      if (event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
          (event.key.keysym.sym == SDLK_PERIOD || event.key.keysym.sym == SDLK_ESCAPE)) {
        skip_key = true;
      }
      input.HandleEvent(event);
    }

    const bool shell_up = shell.screen != ShellScreen::Hidden;
    // audio-video.md: 43 starts a menu transition or a choice, 44 marks the
    // end of that transition. These menus do not slide, so 44 follows 43 on
    // the same frame the screen appears. Neither sound is a hover.
    if (shell.screen != heard_screen) {
      if (shell_up) {
        mixer.PlaySfx(SfxId::MenuConfirm);
        mixer.PlaySfx(SfxId::MenuClick);
      }
      heard_screen = shell.screen;
    }
    const bool ui = osk.open || menu.open || viewer.open || maps.listing || shell_up;
    input.SetCursorEnabled(!ui);
    const bool playing = maps.active && shell.screen == ShellScreen::Hidden;
    Script* drive = nullptr;
    if (shell_up && menu_scripted) {
      drive = &menu_script;
    } else if (playing && scripted) {
      drive = &script;
    } else if (scripted) {
      drive = &script;
    } else if (menu_scripted) {
      drive = &menu_script;
    }
    if (drive != nullptr) {
      drive->AdvanceTo(script_clock);
      input.SetScriptPad(drive->pad());
    }
    const FrameInput frame_input = input.EndFrame(static_cast<float>(dt));
    auto apply_shell = [&](const ShellCommand& command) {
      if (command.kind == ShellCommand::Kind::Quit) {
        Log("quit");
        quit = true;
        return;
      }
      if (command.kind == ShellCommand::Kind::OpenOsk) {
        osk.text = shell.name();
        osk.Open();
        name_osk = true;
        Log("osk open");
        return;
      }
      if (command.kind == ShellCommand::Kind::OpenViewer) {
        // The main-menu VIEWER row is only built when --debug is set. Refuse
        // the command anyway so a scripted confirm cannot open it.
        if (!options.debug && !options.viewer) {
          return;
        }
        Log("screen viewer");
        if (load_viewer()) {
          viewer.open = true;
          shell.OnViewer();
        }
        return;
      }
      if (command.kind == ShellCommand::Kind::CloseMission) {
        maps.Close();
        watching = false;
      }
      if (command.kind == ShellCommand::Kind::StartMission) {
        const std::string opened = maps.OpenPath(command.path, options.base_w, options.base_h, false, {});
        if (!opened.empty()) {
          Log(opened);
          LogLines(shell.DrainLog());
          return;
        }
        const PlayKind kind = command.mission > 0 && !command.multiplayer
                                  ? PlayKind::Campaign
                                  : (command.multiplayer ? PlayKind::Skirmish : shell.kind());
        const int number = kind == PlayKind::Campaign ? command.mission : 0;
        arm_map(command.path, kind, number, true, command.opponents, command.predict, command.difficulty);
        shell.OnStarted();
      }
      LogLines(shell.DrainLog());
    };

    if (video.open()) {
      if (skip_key) {
        Log("video skipped");
        video.Close();
        mixer.SetMusicPaused(false);
        video_us = 0;
      }
    } else if (osk.open) {
      Navigate(osk, frame_input.left_x, frame_input.left_y, frame_input, static_cast<float>(dt), nav_hold, nav_dx,
               nav_dy);
      if (frame_input.Pressed(Action::Confirm)) {
        if (osk.Activate() == OskResult::Append) {
          mixer.PlaySfx(SfxId::Typing);
        }
      }
      if (frame_input.Pressed(Action::Cancel)) {
        osk.Backspace();
      }
      if (frame_input.Pressed(Action::Command1)) {
        if (osk.Space() == OskResult::Append) {
          mixer.PlaySfx(SfxId::Typing);
        }
      }
      // Y, Start, or Back/F2 close. B on an empty field also closes, so the
      // keyboard cannot trap a controller-only session.
      if (frame_input.Pressed(Action::Command2) || frame_input.Pressed(Action::Menu) ||
          frame_input.Pressed(Action::Osk)) {
        osk.Confirm();
      }
      if (!osk.open && name_osk) {
        shell.SetName(osk.text);
        name_osk = false;
        Log("osk close");
        Log("campaign name=" + shell.name());
      } else if (!osk.open) {
        Log("osk close");
      }
    } else if (shell.screen != ShellScreen::Hidden) {
      int dir = 0;
      if (frame_input.Pressed(Action::CameraUp) || frame_input.left_y < -0.5f) {
        dir = -1;
      } else if (frame_input.Pressed(Action::CameraDown) || frame_input.left_y > 0.5f) {
        dir = 1;
      }
      if (dir == 0) {
        nav_hold = 0.f;
        nav_dy = 0;
      } else if (dir != nav_dy || nav_hold >= 0.18f) {
        shell.Move(dir);
        nav_dy = dir;
        nav_hold = 0.f;
      } else {
        nav_hold += static_cast<float>(dt);
      }
      int side = 0;
      if (frame_input.Pressed(Action::CameraLeft) || frame_input.left_x < -0.5f) {
        side = -1;
      } else if (frame_input.Pressed(Action::CameraRight) || frame_input.left_x > 0.5f) {
        side = 1;
      }
      if (side != 0 && (side != nav_dx || nav_hold >= 0.18f)) {
        shell.Adjust(side);
        nav_dx = side;
      } else if (side == 0) {
        nav_dx = 0;
      }
      if (frame_input.Pressed(Action::Osk) && shell.TextField()) {
        osk.text = shell.name();
        osk.Open();
        name_osk = true;
        Log("osk open");
      }
      if (frame_input.Pressed(Action::Confirm) && !osk.open) {
        const Uint32 buttons = SDL_GetMouseState(nullptr, nullptr);
        const bool mouse = (buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        if (mouse) {
          const int hit = shell.Hit(static_cast<int>(std::lround(frame_input.cursor_x)),
                                    static_cast<int>(std::lround(frame_input.cursor_y)));
          if (hit >= 0) {
            shell.SetIndex(hit);
            mixer.PlaySfx(SfxId::MenuConfirm);
            apply_shell(shell.Confirm());
          }
        } else {
          mixer.PlaySfx(SfxId::MenuConfirm);
          apply_shell(shell.Confirm());
        }
      }
      if (frame_input.Pressed(Action::Cancel)) {
        apply_shell(shell.Cancel());
      }
      const Uint32 held = SDL_GetMouseState(nullptr, nullptr);
      const bool over = (held & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0 &&
                        shell.Hit(static_cast<int>(std::lround(frame_input.cursor_x)),
                                  static_cast<int>(std::lround(frame_input.cursor_y))) >= 0;
      if (over && !menu_held) {
        mixer.PlaySfx(SfxId::MenuHold, 1.f, 1.f, true);
        menu_held = true;
      } else if (!over && menu_held) {
        mixer.StopSfx(SfxId::MenuHold);
        menu_held = false;
      }
      if (frame_input.Pressed(Action::Menu)) {
        apply_shell(shell.PauseKey());
      }
      LogLines(shell.DrainLog());
    } else if (menu.open) {
      int dir = 0;
      if (frame_input.Pressed(Action::CameraUp) || frame_input.left_y < -0.5f) {
        dir = -1;
      } else if (frame_input.Pressed(Action::CameraDown) || frame_input.left_y > 0.5f) {
        dir = 1;
      }
      if (dir == 0) {
        nav_hold = 0.f;
        nav_dy = 0;
      } else if (dir != nav_dy || nav_hold >= 0.18f) {
        menu.index = (menu.index + dir + kMenuCount) % kMenuCount;
        nav_dy = dir;
        nav_hold = 0.f;
      } else {
        nav_hold += static_cast<float>(dt);
      }
      if (frame_input.Pressed(Action::Confirm)) {
        if (menu.index == 1) {
          maps.listing = true;
          maps.list_index = 0;
        } else if (menu.index == 2) {
          if (options.debug || options.viewer) {
            Log("screen viewer");
            if (load_viewer()) {
              viewer.open = true;
            }
          }
        } else if (menu.index == 3) {
          osk.Open();
          Log("osk open");
        }
        menu.open = false;
      }
      if (frame_input.Pressed(Action::Cancel) || frame_input.Pressed(Action::Menu)) {
        menu.open = false;
      }
    } else if (maps.listing) {
      const int dir = list_axis.Fire(
          AxisDir(frame_input.Down(Action::CameraUp) || frame_input.left_y < -0.5f,
                  frame_input.Down(Action::CameraDown) || frame_input.left_y > 0.5f),
          static_cast<float>(dt));
      if (dir != 0 && !maps.names.empty()) {
        const int count = static_cast<int>(maps.names.size());
        maps.list_index = (maps.list_index + dir + count) % count;
      }
      if (frame_input.Pressed(Action::Confirm)) {
        const std::string opened = maps.OpenListed(options.base_w, options.base_h);
        if (!opened.empty()) {
          Log(opened);
        }
      }
      if (frame_input.Pressed(Action::Cancel) || frame_input.Pressed(Action::Menu)) {
        maps.listing = false;
      }
    } else if (viewer.open) {
      ViewerInput viewer_input;
      viewer_input.dt = static_cast<float>(dt);
      viewer_input.fast = frame_input.Down(Action::AddSelect) || frame_input.Down(Action::Queue);
      viewer_input.file_dir = file_axis.Fire(
          AxisDir(frame_input.Down(Action::CyclePrev), frame_input.Down(Action::CycleNext)),
          static_cast<float>(dt));
      viewer_input.sprite_dir = sprite_axis.Fire(
          AxisDir(frame_input.Down(Action::CameraUp) || frame_input.left_y < -0.5f,
                  frame_input.Down(Action::CameraDown) || frame_input.left_y > 0.5f),
          static_cast<float>(dt));
      viewer_input.frame_dir = frame_axis.Fire(
          AxisDir(frame_input.Down(Action::CameraLeft) || frame_input.left_x < -0.5f,
                  frame_input.Down(Action::CameraRight) || frame_input.left_x > 0.5f),
          static_cast<float>(dt));
      if (frame_input.Pressed(Action::Command2)) {
        viewer_input.palette_dir = 1;
      } else if (frame_input.Pressed(Action::Command1)) {
        viewer_input.palette_dir = -1;
      }
      viewer_input.toggle_play = frame_input.Pressed(Action::Confirm);
      viewer.Handle(viewer_input);
      if (frame_input.Pressed(Action::Cancel)) {
        viewer.open = false;
        if (options.map.empty() && options.mission.empty()) {
          shell.Show(ShellScreen::Main);
          LogLines(shell.DrainLog());
        }
      }
      if (frame_input.Pressed(Action::Menu)) {
        menu.open = true;
        menu.index = 0;
      }
    } else if (maps.active) {
      maps.Scroll(frame_input.camera_dx, frame_input.camera_dy, frame_input.cursor_x, frame_input.cursor_y,
                  options.base_w, options.base_h, static_cast<float>(dt), bindings.camera_speed);
      const int cam_x = static_cast<int>(std::floor(maps.cam_x));
      const int cam_y = static_cast<int>(std::floor(maps.cam_y));
      const int world_x = cam_x + static_cast<int>(std::lround(frame_input.cursor_x));
      const int world_y = cam_y + static_cast<int>(std::lround(frame_input.cursor_y));
      if (frame_input.Pressed(Action::Confirm)) {
        dragging = true;
        boxing = false;
        anchor_x = world_x;
        anchor_y = world_y;
      }
      if (dragging && frame_input.Down(Action::Confirm)) {
        const int cx = static_cast<int>(std::lround(frame_input.cursor_x));
        const int cy = static_cast<int>(std::lround(frame_input.cursor_y));
        const int sx = anchor_x - cam_x;
        const int sy = anchor_y - cam_y;
        if (std::abs(cx - sx) + std::abs(cy - sy) > 4) {
          boxing = true;
        }
      }
      if (frame_input.Released(Action::Confirm)) {
        if (boxing) {
          maps.PlayBox(anchor_x, anchor_y, world_x, world_y, frame_input.Down(Action::AddSelect));
        } else {
          maps.PlayClick(world_x, world_y, frame_input.Down(Action::AddSelect));
        }
        dragging = false;
        boxing = false;
      }
      if (frame_input.Pressed(Action::Command1)) {
        const int target = maps.PlayUnitAt(world_x, world_y);
        if (target >= 0 && maps.play().owner(target) != kPlayerOwner) {
          if (maps.PlayAttack(target)) {
            Log("attack " + std::to_string(target));
          }
        } else {
          const bool queued = frame_input.Down(Action::Queue);
          if (maps.PlayOrderAt(world_x, world_y, queued, map_time_ms)) {
            Log(std::string(queued ? "queue move" : "move"));
          }
        }
      }
      if (frame_input.Pressed(Action::Command2)) {
        maps.PlayStop();
        Log("stop");
      }
      if (frame_input.Pressed(Action::CyclePrev)) {
        maps.PlayCycle(-1, options.base_w, options.base_h);
      }
      if (frame_input.Pressed(Action::CycleNext)) {
        maps.PlayCycle(1, options.base_w, options.base_h);
      }
      if (frame_input.Pressed(Action::GroupPrev)) {
        maps.PlayGroup(0, frame_input.Down(Action::AddSelect));
      }
      if (frame_input.Pressed(Action::GroupNext)) {
        maps.PlayGroup(1, frame_input.Down(Action::AddSelect));
      }
      if (frame_input.Pressed(Action::Osk)) {
        // Back. In normal play this opens pause. The cell overlay is a debug
        // screen and only toggles with --debug. docs/DEVICE.md.
        if (options.debug) {
          maps.debug = !maps.debug;
          Log(std::string("debug overlay ") + (maps.debug ? "on" : "off"));
        } else {
          apply_shell(shell.PauseKey());
        }
      }
      if (frame_input.Pressed(Action::Menu)) {
        apply_shell(shell.PauseKey());
      }
      if (frame_input.Pressed(Action::Cancel)) {
        if (dragging || boxing || maps.SelectedCount() > 0) {
          dragging = false;
          boxing = false;
          maps.PlayDeselect();
        } else if (options.debug) {
          // Milestone-1 input test. Closing the map while the shell is hidden
          // falls through to DrawFrame (four squares and the button line).
          maps.Close();
        }
      }
    } else if (options.debug) {
      // Milestone-1 input test. These buttons only run after --debug has
      // closed the map onto that screen. A normal launch never reaches here.
      nav_hold = 0.f;
      if (frame_input.Pressed(Action::Confirm)) {
        dragging = true;
        boxing = false;
        anchor_x = static_cast<int>(std::lround(frame_input.cursor_x));
        anchor_y = static_cast<int>(std::lround(frame_input.cursor_y));
      }
      if (dragging && frame_input.Down(Action::Confirm)) {
        const int cx = static_cast<int>(std::lround(frame_input.cursor_x));
        const int cy = static_cast<int>(std::lround(frame_input.cursor_y));
        if (std::abs(cx - anchor_x) + std::abs(cy - anchor_y) > 4) {
          boxing = true;
        }
      }
      if (frame_input.Released(Action::Confirm)) {
        if (boxing) {
          const int x1 = static_cast<int>(std::lround(frame_input.cursor_x));
          const int y1 = static_cast<int>(std::lround(frame_input.cursor_y));
          Log("box-select " + std::to_string(anchor_x) + " " + std::to_string(anchor_y) + " " + std::to_string(x1) +
              " " + std::to_string(y1) + " add=" + (frame_input.Down(Action::AddSelect) ? "1" : "0") +
              " queue=" + (frame_input.Down(Action::Queue) ? "1" : "0"));
        }
        dragging = false;
        boxing = false;
      }
      if (frame_input.Pressed(Action::Command1)) {
        Log(std::string("command 1 queue=") + (frame_input.Down(Action::Queue) ? "1" : "0"));
      }
      if (frame_input.Pressed(Action::Command2)) {
        Log(std::string("command 2 queue=") + (frame_input.Down(Action::Queue) ? "1" : "0"));
      }
      if (frame_input.Pressed(Action::CyclePrev)) {
        --cycle;
      }
      if (frame_input.Pressed(Action::CycleNext)) {
        ++cycle;
      }
      if (frame_input.Pressed(Action::GroupPrev)) {
        --group;
      }
      if (frame_input.Pressed(Action::GroupNext)) {
        ++group;
      }
      if (frame_input.Pressed(Action::Menu)) {
        menu.open = true;
        menu.index = 0;
      }
      if (frame_input.Pressed(Action::Osk)) {
        osk.Open();
        Log("osk open");
      }
    }

    if (drive != nullptr && maps.active && shell.screen == ShellScreen::Hidden) {
      for (const ScriptOrder& order : drive->TakeOrders()) {
        if (order.kind == ScriptOrder::Kind::Select) {
          maps.PlaySelectIds(order.ids);
          std::string line = "select";
          for (int id : order.ids) {
            line += " ";
            line += std::to_string(id);
          }
          Log(line + " count=" + std::to_string(maps.SelectedCount()));
        } else if (order.kind == ScriptOrder::Kind::Attack) {
          const int target = order.ids.empty() ? -1 : order.ids.front();
          const bool sent = maps.PlayAttack(target);
          Log("attack " + std::to_string(target) + (sent ? " sent" : " idle"));
        } else if (order.kind == ScriptOrder::Kind::Move) {
          const bool sent = maps.PlayOrderCell(order.x, order.y);
          Log("move " + std::to_string(order.x) + "," + std::to_string(order.y) + (sent ? " sent" : " idle"));
        } else if (order.kind == ScriptOrder::Kind::Kill) {
          if (!options.headless || options.script.empty() || drive != &script) {
            Log("kill is only valid with --headless and --script");
            code = 1;
            quit = true;
            break;
          }
          const int id = order.ids.empty() ? -1 : order.ids.front();
          if (!maps.PlayDebugKill(id)) {
            Log("kill " + std::to_string(id) + " failed");
            code = 1;
            quit = true;
            break;
          }
          Log("debug kill " + std::to_string(id));
        }
      }
    }
    audio_hub.cam_x = static_cast<int>(std::floor(maps.cam_x));
    audio_hub.cam_y = static_cast<int>(std::floor(maps.cam_y));
    audio_hub.base_w = options.base_w;
    if (maps.active && shell.screen == ShellScreen::Hidden && !video.open()) {
      const int64_t step = (scripted || menu_scripted || options.sim_set)
                               ? kSimTickMs
                               : static_cast<int64_t>(std::llround(dt * 1000.0));
      const int64_t before = maps.play().now();
      maps.PlayTick(step);
      if (watching) {
        const std::string note = watch.Step(RosterFromPlay(maps.play()), before, maps.play().now());
        LogLines(note);
        if (watch.ended()) {
          shell.SetResult(watch.state().end, watch.state().tick, maps.play().score(kPlayerOwner));
          LogLines(shell.DrainLog());
        }
      }
    }
    maps.show_fps = shell.show_fps();
    mixer.SetSfxVolume(shell.sfx_volume());
    mixer.SetMusicVolume(shell.music_volume());
    const int64_t wall_ms = std::chrono::duration_cast<std::chrono::milliseconds>(clock::now().time_since_epoch()).count();
    // The Esc menu keeps the mission track, including its one-second restart.
    // It does not switch to the menu track. Title, briefing and score do not restart.
    const bool mission_audio =
        maps.active && (shell.screen == ShellScreen::Hidden || shell.screen == ShellScreen::Pause);
    if (!video.open() && intro_on >= 0 && intro_on == intro_step && intro_step < kStartupMovieCount) {
      ++intro_step;
      intro_on = -1;
    }
    if (shell.screen == ShellScreen::Main && !maps.active && !options.viewer && intro_step < kStartupMovieCount &&
        !video.open()) {
      const char* name = kStartupMovies[intro_step];
      const std::string path = FindMovie(payload, movies_dir, name);
      if (path.empty()) {
        Log(std::string("video: ") + name + " was not found");
        ++intro_step;
      } else {
        const std::string started = StartMovie(video, mixer, path);
        if (!started.empty()) {
          Log(started);
          ++intro_step;
        } else {
          intro_on = intro_step;
          video_us = 0;
        }
      }
    }
    if (!video.open() && intro_step == kStartupMovieCount && !intro_music && shell.screen == ShellScreen::Main &&
        !maps.active && !options.viewer) {
      intro_music = true;
      music.PlayNumber(mixer, kMenuTrack, false);
    }
    if (shell.screen == ShellScreen::Ending) {
      if (!ending_tried && !video.open()) {
        ending_tried = true;
        music.Stop(mixer);
        const std::string path = FindMovie(payload, movies_dir, kEndingMovie);
        if (path.empty()) {
          Log(std::string("video: ") + kEndingMovie + " was not found");
        } else {
          const std::string started = StartMovie(video, mixer, path);
          if (!started.empty()) {
            Log(started);
          } else {
            video_us = 0;
          }
        }
      }
    }
    if (shell.screen == ShellScreen::Result && !result_music && !video.open()) {
      result_music = true;
      const int track = shell.result_end() == MissionEnd::Win ? kWinTrack : kLossTrack;
      music.PlayNumber(mixer, track, false);
    }
    if (shell.screen != ShellScreen::Result) {
      result_music = false;
    }
    if (mission_audio) {
      if (music_key && shell.screen == ShellScreen::Hidden) {
        music_key = false;
        const int track = RandomCdTrack(static_cast<uint32_t>(wall_ms), kDiscTracks);
        music.PlayNumber(mixer, track, true);
        mixer.PlaySfx(SfxId::AmmoClick);
        mission_music = true;
      } else if (!mission_music) {
        const uint32_t value = ReadObjectives(maps.renderer().map().settings).cd_track;
        const int track = MissionCdTrack(value, static_cast<uint32_t>(wall_ms), kDiscTracks);
        music.PlayNumber(mixer, track, true);
        mission_music = true;
      }
      if (!video.open()) {
        music.Poll(mixer, wall_ms);
      }
    } else {
      mission_music = false;
    }
    if (video.open()) {
      mixer.SetMusicPaused(true);
      video_us += dt * 1000000.0;
      int steps = 0;
      while (video.open() && video_us >= video.us_per_frame() && steps < 4) {
        bool done = false;
        const std::string advanced = video.Next(&done);
        video_us -= video.us_per_frame();
        ++steps;
        if (!advanced.empty() || done) {
          if (!advanced.empty()) {
            Log(advanced);
          }
          video.Close();
          mixer.SetMusicPaused(false);
          break;
        }
        if (!video.audio().empty() && video.audio_channels() > 0) {
          const int samples = static_cast<int>(video.audio().size() / static_cast<size_t>(video.audio_channels()));
          mixer.PushStream(video.audio().data(), samples, video.audio_rate(), video.audio_channels());
        }
      }
    } else {
      mixer.SetMusicPaused(false);
    }

    FrameView view;
    view.show_fps = shell.show_fps();
    view.fps = fps;
    view.frame_ms = frame_ms;
    view.cursor_x = static_cast<int>(std::lround(frame_input.cursor_x));
    view.cursor_y = static_cast<int>(std::lround(frame_input.cursor_y));
    view.box = boxing;
    view.box_x0 = anchor_x;
    view.box_y0 = anchor_y;
    view.box_x1 = view.cursor_x;
    view.box_y1 = view.cursor_y;
    view.add_select = frame_input.Down(Action::AddSelect);
    view.queue = frame_input.Down(Action::Queue);
    view.cycle = cycle;
    view.group = group;
    view.command1 = frame_input.Pressed(Action::Command1);
    view.command2 = frame_input.Pressed(Action::Command2);
    view.menu = menu;
    view.osk = &osk;
    // A long headless sim does not need a picture of every tick. mp3 was
    // spending most of a 60 s run inside the renderer. Draw the last frame.
    const bool skip_paint = options.headless && options.sim_set && frame_limit > 1 && frame + 1 < frame_limit;
    if (skip_paint) {
      if (!options.anim_time_set) {
        map_time_ms += static_cast<int64_t>(std::llround(dt * 1000.0));
      }
      if ((scripted || menu_scripted || options.sim_set) && !video.open()) {
        script_clock += kSimTickMs;
      }
      ++frame;
      if (frame_limit > 0 && frame >= frame_limit) {
        quit = true;
      }
      continue;
    }
    const bool shell_overlay = shell.screen == ShellScreen::Pause || shell.screen == ShellScreen::Result;
    const bool shell_full = shell.screen != ShellScreen::Hidden && !shell_overlay;
    if (shell_full) {
      shell.Draw(fb, view.cursor_x, view.cursor_y);
    } else if (maps.active && !(view.osk && view.osk->open) && !viewer.open) {
      const auto paint_start = clock::now();
      int box_x0 = anchor_x;
      int box_y0 = anchor_y;
      int box_x1 = view.cursor_x;
      int box_y1 = view.cursor_y;
      if (boxing) {
        const int cam_x = static_cast<int>(std::floor(maps.cam_x));
        const int cam_y = static_cast<int>(std::floor(maps.cam_y));
        box_x0 = anchor_x - cam_x;
        box_y0 = anchor_y - cam_y;
      }
      const std::string draw_error = maps.Draw(fb, fps, render_ms, view.cursor_x, view.cursor_y, map_time_ms,
                                               !options.headless, boxing, box_x0, box_y0, box_x1, box_y1);
      render_ms = std::chrono::duration<double, std::milli>(clock::now() - paint_start).count();
      if (!draw_error.empty()) {
        Log(draw_error);
        if (options.headless) {
          code = 1;
          quit = true;
        }
      }
      if (shell_overlay) {
        shell.Draw(fb, view.cursor_x, view.cursor_y);
      }
      if (menu.open) {
        DrawMenu(fb, menu);
      }
      if (maps.listing) {
        DrawMapList(fb, maps.names, maps.list_index);
      }
    } else if (viewer.open && !(view.osk && view.osk->open) && !shell_full) {
      viewer.Draw(fb);
      if (menu.open) {
        DrawMenu(fb, menu);
      }
      if (maps.listing) {
        DrawMapList(fb, maps.names, maps.list_index);
      }
    } else if (options.debug) {
      // Milestone-1 input test: four colored squares and the button line.
      // Reachable only after --debug closes a map with B and nothing selected.
      if (!input_test_logged) {
        input_test_logged = true;
        Log("screen input-test");
      }
      DrawFrame(fb, view);
      if (maps.listing) {
        DrawMapList(fb, maps.names, maps.list_index);
      }
    } else if (!options.viewer) {
      // Do not leave a normal session on the input test. A closed map returns
      // to the main menu instead.
      if (shell.screen == ShellScreen::Hidden) {
        shell.Show(ShellScreen::Main);
        LogLines(shell.DrainLog());
      }
      shell.Draw(fb, view.cursor_x, view.cursor_y);
    }
    if (osk.open && shell.screen != ShellScreen::Hidden) {
      DrawOsk(fb, osk);
    }
    if (video.open() && !video.rgba().empty()) {
      BlitInteger(fb, video.rgba().data(), video.width(), video.height());
    }
    if (!options.anim_time_set) {
      map_time_ms += static_cast<int64_t>(std::llround(dt * 1000.0));
    }
    if ((scripted || menu_scripted || options.sim_set) && !video.open()) {
      script_clock += kSimTickMs;
    }

    SDL_UpdateTexture(texture, nullptr, fb.pixels(), fb.pitch());
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_Rect dest{scale.x, scale.y, scale.w, scale.h};
    SDL_RenderCopy(renderer, texture, nullptr, &dest);
    SDL_RenderPresent(renderer);

    if (options.bench_set && frame > 0 && frame_ms > 0) {
      frame_samples.push_back(frame_ms);
      if (static_cast<int>(frame_samples.size()) >= options.bench_frames) {
        LogFrameBench(frame_samples);
        quit = true;
      }
    }
    ++frame;
    if (frame_limit > 0 && frame >= frame_limit) {
      quit = true;
    }
  }

  if (watching) {
    LogLines(watch.FinalLine());
  }

  if (options.sim_set && maps.active) {
    maps.LogPlay();
  }

  if (!options.screenshot.empty()) {
    if (!WritePng(options.screenshot, fb.width(), fb.height(), fb.pixels())) {
      Log("screenshot failed: " + options.screenshot);
      code = 1;
    } else {
      Log("screenshot: " + options.screenshot + " " + std::to_string(fb.width()) + "x" +
          std::to_string(fb.height()));
    }
  }

  SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  return code;
}

} // namespace bd
