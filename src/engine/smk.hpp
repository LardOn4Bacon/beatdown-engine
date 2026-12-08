#pragma once

#include "engine/framebuffer.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Smacker playback through vendored libsmacker (LGPL-2.1). The only movie
// name in the specs is the ending, nichodon.smk (docs/formats/cpg.md).
// No intro file name is specified.

// docs/rules/audio-video.md section 4. Startup is HOT_B, SOAR, STANSUNG.
// NICHODON plays only when the campaign has no next mission.
inline constexpr const char* kStartupMovies[] = {"HOT_B.SMK", "SOAR.SMK", "STANSUNG.SMK"};
inline constexpr int kStartupMovieCount = 3;
inline constexpr const char* kEndingMovie = "NICHODON.SMK";

class SmackerMovie {
 public:
  SmackerMovie();
  ~SmackerMovie();

  SmackerMovie(const SmackerMovie&) = delete;
  SmackerMovie& operator=(const SmackerMovie&) = delete;

  std::string Open(const std::string& path);
  void Close();
  bool open() const { return smk_ != nullptr; }

  int width() const { return width_; }
  int height() const { return height_; }
  int frame_count() const { return frame_count_; }
  int frame_index() const { return frame_index_; }
  double us_per_frame() const { return us_per_frame_; }

  // Unpack the next frame, starting with frame 0. `done` is set when the
  // file has no further frame. The RGBA buffer is width * height, and the
  // height is doubled when libsmacker reports Y-double or Y-interlace
  // (the library leaves scaling to the caller).
  std::string Next(bool* done);

  const std::vector<uint8_t>& rgba() const { return rgba_; }
  int audio_rate() const { return audio_rate_; }
  int audio_channels() const { return audio_channels_; }
  const std::vector<int16_t>& audio() const { return audio_; }

 private:
  void* smk_ = nullptr;
  int width_ = 0;
  int height_ = 0;
  int stored_height_ = 0;
  int frame_count_ = 0;
  int frame_index_ = -1;
  double us_per_frame_ = 0;
  bool y_double_ = false;
  std::vector<uint8_t> rgba_;
  int audio_rate_ = 0;
  int audio_channels_ = 0;
  unsigned char track_mask_ = 0;
  unsigned char bitdepth_[7]{};
  unsigned char channels_[7]{};
  unsigned long rate_[7]{};
  std::vector<int16_t> audio_;
};

// Nearest-neighbour integer scale, centered, on black. A frame larger than
// the framebuffer stays at 1x and is clipped.
void BlitInteger(Framebuffer& fb, const uint8_t* rgba, int width, int height);

// Decode `frames` frames (at least 1) to PNG. One frame writes `screenshot`.
// More than one writes screenshot-000.png and so on, and the last frame is
// also written to `screenshot`.
std::string WriteVideoTest(const std::string& path, int frames, const std::string& screenshot);

}  // namespace bd
