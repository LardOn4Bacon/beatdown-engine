#pragma once

#include "engine/mixer.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// A ripped CD track. `number` is the first integer in the file name, or -1
// when the name has none. Track numbers follow docs/rules/audio-video.md.
// The disc has 15 tracks. Track 1 is data. 2 is the menu, 3 a win, 4 a loss.
// A mission uses the map value, or the random rule in 0x413dd0.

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

inline constexpr int kDiscTracks = 15;
inline constexpr int kMenuTrack = 2;
inline constexpr int kWinTrack = 3;
inline constexpr int kLossTrack = 4;

// 0x413dd0. N below 5 plays nothing (returns 0). Otherwise time_ms % N, and
// a result under 5 has 5 added. With N = 15 that is tracks 5..14, and 5..9
// are twice as likely as 10..14. Track 15 is never random.
int RandomCdTrack(uint32_t time_ms, int track_count);

// Low 16 bits of the map value. 2 or more plays that track (nothing if it is
// above the disc). 0 or 1 uses RandomCdTrack.
int MissionCdTrack(uint32_t map_value, uint32_t time_ms, int track_count);

class MusicSession {
 public:
  void Open(const std::string& dir);
  const MusicLibrary& library() const { return library_; }
  int current() const { return number_; }

  // loop waits one second after the track ends, then plays it again.
  // A missing file is logged and plays nothing.
  void PlayNumber(Mixer& mixer, int number, bool loop);
  void Stop(Mixer& mixer);
  void Poll(Mixer& mixer, int64_t now_ms);

 private:
  bool Start(Mixer& mixer);

  MusicLibrary library_{};
  bool opened_ = false;
  int number_ = 0;
  bool loop_ = false;
  bool playing_ = false;
  int64_t ended_ms_ = 0;
};

}  // namespace bd
