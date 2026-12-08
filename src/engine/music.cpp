#include "engine/music.hpp"

#include "engine/log.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace bd {
namespace {

std::string LowerExt(const std::string& name) {
  const size_t dot = name.find_last_of('.');
  if (dot == std::string::npos) {
    return {};
  }
  std::string ext = name.substr(dot + 1);
  for (char& ch : ext) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  return ext;
}

int FirstNumber(const std::string& name) {
  const size_t dot = name.find_last_of('.');
  const std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
  size_t i = 0;
  while (i < stem.size() && !std::isdigit(static_cast<unsigned char>(stem[i]))) {
    ++i;
  }
  if (i >= stem.size()) {
    return -1;
  }
  int value = 0;
  while (i < stem.size() && std::isdigit(static_cast<unsigned char>(stem[i]))) {
    value = value * 10 + (stem[i] - '0');
    ++i;
    if (value > 9999) {
      break;
    }
  }
  return value;
}

bool MusicExt(const std::string& ext) { return ext == "wav" || ext == "ogg" || ext == "flac"; }

}  // namespace

MusicLibrary ScanMusicDir(const std::string& dir) {
  MusicLibrary library;
  if (dir.empty()) {
    return library;
  }
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec) || ec) {
    library.error = "music folder not found: " + dir;
    return library;
  }
  try {
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(dir, ec)) {
      if (ec || !entry.is_regular_file()) {
        continue;
      }
      const std::string name = entry.path().filename().string();
      if (!MusicExt(LowerExt(name))) {
        continue;
      }
      MusicFile file;
      file.number = FirstNumber(name);
      file.name = name;
      file.path = entry.path().string();
      library.files.push_back(std::move(file));
    }
  } catch (const std::filesystem::filesystem_error& err) {
    library.error = err.what();
    return library;
  }
  std::sort(library.files.begin(), library.files.end(), [](const MusicFile& a, const MusicFile& b) {
    const bool an = a.number >= 0;
    const bool bn = b.number >= 0;
    if (an != bn) {
      return an;
    }
    if (an && a.number != b.number) {
      return a.number < b.number;
    }
    return a.name < b.name;
  });
  return library;
}

int RandomCdTrack(uint32_t time_ms, int track_count) {
  if (track_count < 5) {
    return 0;
  }
  uint32_t result = time_ms % static_cast<uint32_t>(track_count);
  if (result < 5) {
    result += 5;
  }
  return static_cast<int>(result);
}

int MissionCdTrack(uint32_t map_value, uint32_t time_ms, int track_count) {
  if (track_count < 5) {
    return 0;
  }
  const uint32_t low = map_value & 0xffffu;
  if (low >= 2) {
    if (low > static_cast<uint32_t>(track_count)) {
      return 0;
    }
    return static_cast<int>(low);
  }
  return RandomCdTrack(time_ms, track_count);
}

void MusicSession::Open(const std::string& dir) {
  opened_ = true;
  library_ = ScanMusicDir(dir);
  if (!library_.error.empty()) {
    Log(library_.error);
    return;
  }
  if (library_.files.empty()) {
    Log("music: folder has no wav, ogg, or flac tracks");
    return;
  }
  Log("music: " + std::to_string(library_.files.size()) + " tracks in " + dir);
}

bool MusicSession::Start(Mixer& mixer) {
  const MusicFile* file = nullptr;
  for (const MusicFile& known : library_.files) {
    if (known.number == number_) {
      file = &known;
      break;
    }
  }
  if (file == nullptr) {
    if (opened_ && number_ > 0) {
      Log("music: track " + std::to_string(number_) + " is not in the folder");
    }
    mixer.ClearMusic();
    playing_ = false;
    return false;
  }
  PcmBuffer pcm;
  const std::string error = LoadPcmFile(file->path, pcm);
  if (!error.empty()) {
    Log("music: " + file->name + ": " + error);
    mixer.ClearMusic();
    playing_ = false;
    return false;
  }
  Log(std::string("music play ") + file->name + (loop_ ? " loop" : ""));
  mixer.SetMusic(std::move(pcm), false);
  playing_ = true;
  ended_ms_ = 0;
  return true;
}

void MusicSession::PlayNumber(Mixer& mixer, int number, bool loop) {
  if (number <= 0) {
    Stop(mixer);
    return;
  }
  if (playing_ && number_ == number && loop_ == loop && mixer.music_active()) {
    return;
  }
  number_ = number;
  loop_ = loop;
  Start(mixer);
}

void MusicSession::Stop(Mixer& mixer) {
  number_ = 0;
  loop_ = false;
  playing_ = false;
  ended_ms_ = 0;
  mixer.ClearMusic();
}

void MusicSession::Poll(Mixer& mixer, int64_t now_ms) {
  if (!playing_ || !loop_ || number_ <= 0) {
    return;
  }
  if (mixer.music_active()) {
    ended_ms_ = 0;
    return;
  }
  if (ended_ms_ == 0) {
    ended_ms_ = now_ms;
    return;
  }
  if (now_ms - ended_ms_ >= 1000) {
    Start(mixer);
  }
}

}  // namespace bd
