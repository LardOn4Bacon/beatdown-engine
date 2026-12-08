#pragma once

#include "engine/mixer.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// A ripped CD track. `number` is the first integer in the file name, or -1
// when the name has none. docs/formats/map-objects.md: settings +0x24 is the
// CD track. Values below 2 mean a random track numbered 5 or higher.
// "2 or more picks that track" is marked as a guess there; PickMissionTrack
// follows that guess and says so in `why` when asked.

struct MusicFile {
  int number = -1;
  std::string name;
  std::string path;
};

struct MusicLibrary {
  std::vector<MusicFile> files;
  std::string error;
};

MusicLibrary ScanMusicDir(const std::string& dir);

// Empty path means no track. Not an error: missing music is not fatal.
std::string PickMissionTrack(const std::vector<MusicFile>& files, uint32_t cd_track, uint32_t rng, std::string* why);

class MusicSession {
 public:
  void Open(const std::string& dir);
  const MusicLibrary& library() const { return library_; }
  bool menu() const { return menu_; }

  void PlayMenu(Mixer& mixer);
  void PlayMission(Mixer& mixer, uint32_t cd_track, uint32_t rng);
  void Stop(Mixer& mixer);
  // Menu playback advances to the next file when the current one ends.
  void Poll(Mixer& mixer);

 private:
  bool Start(Mixer& mixer, const MusicFile& file, bool loop);

  MusicLibrary library_{};
  bool opened_ = false;
  bool menu_ = false;
  bool started_ = false;
  int index_ = 0;
  int misses_ = 0;
  std::string mission_key_;
  uint32_t rng_ = 1;
};

}  // namespace bd
