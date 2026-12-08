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

std::string PickMissionTrack(const std::vector<MusicFile>& files, uint32_t cd_track, uint32_t rng, std::string* why) {
  if (cd_track >= 2) {
    // map-objects.md marks this as a guess: 2 or more picks that track.
    for (const MusicFile& file : files) {
      if (file.number == static_cast<int>(cd_track)) {
        if (why) {
          why->clear();
        }
        return file.path;
      }
    }
    if (why) {
      *why = "music track " + std::to_string(cd_track) + " is not in the folder";
    }
    return {};
  }
  std::vector<const MusicFile*> pool;
  for (const MusicFile& file : files) {
    if (file.number >= 5) {
      pool.push_back(&file);
    }
  }
  if (pool.empty()) {
    if (why) {
      *why = "music: no ripped track numbered 5 or higher";
    }
    return {};
  }
  const uint32_t pick = rng % static_cast<uint32_t>(pool.size());
  if (why) {
    why->clear();
  }
  return pool[pick]->path;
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

bool MusicSession::Start(Mixer& mixer, const MusicFile& file, bool loop) {
  PcmBuffer pcm;
  const std::string error = LoadPcmFile(file.path, pcm);
  if (!error.empty()) {
    Log("music: " + file.name + ": " + error);
    mixer.ClearMusic();
    return false;
  }
  Log(std::string("music play ") + file.name + (loop ? " loop" : ""));
  mixer.SetMusic(std::move(pcm), loop);
  return true;
}

void MusicSession::PlayMenu(Mixer& mixer) {
  if (menu_ && started_) {
    return;
  }
  menu_ = true;
  started_ = false;
  index_ = 0;
  misses_ = 0;
  mission_key_.clear();
  if (library_.files.empty()) {
    mixer.ClearMusic();
    return;
  }
  // Menus have no CD track in the specs. Play the folder in order.
  started_ = Start(mixer, library_.files[0], false);
  if (!started_) {
    misses_ = 1;
    index_ = library_.files.size() > 1 ? 1 : 0;
  }
}

void MusicSession::PlayMission(Mixer& mixer, uint32_t cd_track, uint32_t rng) {
  const std::string key = std::to_string(cd_track);
  if (!menu_ && mission_key_ == key && (mixer.music_active() || library_.files.empty())) {
    return;
  }
  menu_ = false;
  started_ = false;
  mission_key_ = key;
  rng_ = rng == 0 ? 1 : rng;
  std::string why;
  const std::string path = PickMissionTrack(library_.files, cd_track, rng_, &why);
  if (path.empty()) {
    if (!why.empty()) {
      Log(why);
    }
    mixer.ClearMusic();
    return;
  }
  MusicFile file;
  file.path = path;
  file.name = path;
  for (const MusicFile& known : library_.files) {
    if (known.path == path) {
      file = known;
      break;
    }
  }
  Start(mixer, file, true);
}

void MusicSession::Stop(Mixer& mixer) {
  menu_ = false;
  started_ = false;
  mission_key_.clear();
  mixer.ClearMusic();
}

void MusicSession::Poll(Mixer& mixer) {
  if (!menu_ || library_.files.empty()) {
    return;
  }
  if (mixer.music_active()) {
    return;
  }
  if (!started_) {
    if (misses_ >= static_cast<int>(library_.files.size())) {
      menu_ = false;
      return;
    }
    const int index = index_ % static_cast<int>(library_.files.size());
    started_ = Start(mixer, library_.files[static_cast<size_t>(index)], false);
    if (!started_) {
      ++misses_;
      index_ = (index_ + 1) % static_cast<int>(library_.files.size());
    }
    return;
  }
  misses_ = 0;
  index_ = (index_ + 1) % static_cast<int>(library_.files.size());
  started_ = Start(mixer, library_.files[static_cast<size_t>(index_)], false);
  if (!started_) {
    ++misses_;
  }
}

}  // namespace bd
