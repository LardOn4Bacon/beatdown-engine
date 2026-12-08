#include "engine/smk.hpp"

#include "engine/png.hpp"

#include "smacker.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace bd {
namespace {

smk Obj(void* pointer) { return reinterpret_cast<smk>(pointer); }

int16_t Sample8(unsigned char byte) {
  const int value = static_cast<int>(static_cast<int8_t>(byte));
  return static_cast<int16_t>(value << 8);
}

int16_t Sample16(const unsigned char* bytes) {
  const uint16_t raw = static_cast<uint16_t>(bytes[0] | (static_cast<uint16_t>(bytes[1]) << 8));
  return static_cast<int16_t>(raw);
}

std::string NumberedPng(const std::string& path, int index) {
  char suffix[16];
  std::snprintf(suffix, sizeof suffix, "-%03d", index);
  const size_t dot = path.find_last_of('.');
  const size_t slash = path.find_last_of("/\\");
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
    return path + suffix;
  }
  return path.substr(0, dot) + suffix + path.substr(dot);
}

}  // namespace

SmackerMovie::SmackerMovie() = default;

SmackerMovie::~SmackerMovie() { Close(); }

std::string SmackerMovie::Open(const std::string& path) {
  Close();
  std::error_code ec;
  const auto bytes = std::filesystem::file_size(path, ec);
  if (ec || bytes < 64) {
    return "could not open smacker file: " + path;
  }
  smk movie = smk_open_file(path.c_str(), SMK_MODE_MEMORY);
  if (movie == nullptr) {
    return "could not open smacker file: " + path;
  }
  unsigned char mask = 0;
  if (smk_info_audio(movie, &mask, channels_, bitdepth_, rate_) != 0) {
    smk_close(movie);
    return "smacker audio info failed: " + path;
  }
  const unsigned char enable = static_cast<unsigned char>(mask | SMK_VIDEO_TRACK);
  if (smk_enable_all(movie, enable) != 0) {
    smk_close(movie);
    return "smacker enable failed: " + path;
  }
  unsigned long frames = 0;
  double usf = 0;
  if (smk_info_all(movie, nullptr, &frames, &usf) != 0) {
    smk_close(movie);
    return "smacker info failed: " + path;
  }
  unsigned long width = 0;
  unsigned long height = 0;
  unsigned char y_mode = SMK_FLAG_Y_NONE;
  if (smk_info_video(movie, &width, &height, &y_mode) != 0 || width == 0 || height == 0 || width > 4096 ||
      height > 4096) {
    smk_close(movie);
    return "smacker video size is unusable: " + path;
  }
  smk_ = movie;
  stored_height_ = static_cast<int>(height);
  y_double_ = y_mode == SMK_FLAG_Y_DOUBLE || y_mode == SMK_FLAG_Y_INTERLACE;
  width_ = static_cast<int>(width);
  height_ = y_double_ ? stored_height_ * 2 : stored_height_;
  frame_count_ = static_cast<int>(frames);
  us_per_frame_ = usf > 0 ? usf : 100000;
  frame_index_ = -1;
  track_mask_ = mask;
  rgba_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4, 0);
  return {};
}

void SmackerMovie::Close() {
  if (smk_ != nullptr) {
    smk_close(Obj(smk_));
    smk_ = nullptr;
  }
  width_ = 0;
  height_ = 0;
  stored_height_ = 0;
  frame_count_ = 0;
  frame_index_ = -1;
  rgba_.clear();
  audio_.clear();
  audio_rate_ = 0;
  audio_channels_ = 0;
}

std::string SmackerMovie::Next(bool* done) {
  if (done) {
    *done = false;
  }
  if (smk_ == nullptr) {
    return "smacker file is not open";
  }
  const char rc = frame_index_ < 0 ? smk_first(Obj(smk_)) : smk_next(Obj(smk_));
  if (rc == SMK_DONE) {
    if (done) {
      *done = true;
    }
    audio_.clear();
    return {};
  }
  if (rc != SMK_MORE && rc != SMK_LAST) {
    return "smacker frame did not decode";
  }
  const unsigned char* palette = smk_get_palette(Obj(smk_));
  const unsigned char* video = smk_get_video(Obj(smk_));
  if (palette == nullptr || video == nullptr) {
    return "smacker frame has no picture";
  }
  const int stored = width_ * stored_height_;
  for (int y = 0; y < stored_height_; ++y) {
    const int rows = y_double_ ? 2 : 1;
    for (int dup = 0; dup < rows; ++dup) {
      uint8_t* dst = rgba_.data() + static_cast<size_t>((y * rows + dup) * width_) * 4;
      const unsigned char* src = video + static_cast<size_t>(y * width_);
      for (int x = 0; x < width_; ++x) {
        const unsigned index = src[x];
        dst[0] = palette[index * 3];
        dst[1] = palette[index * 3 + 1];
        dst[2] = palette[index * 3 + 2];
        dst[3] = 255;
        dst += 4;
      }
    }
  }
  (void)stored;
  audio_.clear();
  audio_rate_ = 0;
  audio_channels_ = 0;
  int base_rate = 0;
  int base_channels = 0;
  for (int track = 0; track < 7; ++track) {
    if ((track_mask_ & (1u << track)) == 0) {
      continue;
    }
    const unsigned char* chunk = smk_get_audio(Obj(smk_), static_cast<unsigned char>(track));
    const unsigned long bytes = smk_get_audio_size(Obj(smk_), static_cast<unsigned char>(track));
    const int channels = channels_[track] == 2 ? 2 : 1;
    const int bits = bitdepth_[track] == 16 ? 16 : 8;
    const int rate = static_cast<int>(rate_[track]);
    const int stride = channels * (bits / 8);
    if (chunk == nullptr || stride == 0 || bytes < static_cast<unsigned long>(stride) || rate < 1000) {
      continue;
    }
    const int frames = static_cast<int>(bytes / static_cast<unsigned long>(stride));
    if (base_rate == 0) {
      base_rate = rate;
      base_channels = channels;
      audio_rate_ = rate;
      audio_channels_ = channels;
      audio_.assign(static_cast<size_t>(frames) * static_cast<size_t>(channels), 0);
    }
    for (int i = 0; i < frames; ++i) {
      const double src_frame = base_rate == rate ? static_cast<double>(i) : static_cast<double>(i) * rate / base_rate;
      const int dst_frame = base_rate == rate ? i : static_cast<int>(src_frame * base_rate / rate);
      if (dst_frame < 0 || dst_frame >= static_cast<int>(audio_.size() / static_cast<size_t>(base_channels))) {
        continue;
      }
      for (int c = 0; c < channels && c < base_channels; ++c) {
        const unsigned char* sample = chunk + static_cast<size_t>((i * channels + c) * (bits / 8));
        const int16_t value = bits == 16 ? Sample16(sample) : Sample8(*sample);
        int32_t mixed = audio_[static_cast<size_t>(dst_frame) * static_cast<size_t>(base_channels) + static_cast<size_t>(c)];
        mixed += value;
        if (mixed > 32767) {
          mixed = 32767;
        }
        if (mixed < -32768) {
          mixed = -32768;
        }
        audio_[static_cast<size_t>(dst_frame) * static_cast<size_t>(base_channels) + static_cast<size_t>(c)] =
            static_cast<int16_t>(mixed);
      }
    }
  }
  ++frame_index_;
  if (rc == SMK_LAST && done) {
    /* The frame is valid. The following Next() reports done. */
  }
  return {};
}

void BlitInteger(Framebuffer& fb, const uint8_t* rgba, int width, int height) {
  fb.Clear(Color{0, 0, 0, 255});
  if (rgba == nullptr || width < 1 || height < 1 || fb.width() < 1 || fb.height() < 1) {
    return;
  }
  int scale = std::min(fb.width() / width, fb.height() / height);
  if (scale < 1) {
    scale = 1;
  }
  const int dw = width * scale;
  const int dh = height * scale;
  const int ox = (fb.width() - dw) / 2;
  const int oy = (fb.height() - dh) / 2;
  uint8_t* dst = fb.pixels();
  const int pitch = fb.pitch();
  for (int y = 0; y < dh; ++y) {
    const int sy = oy + y;
    if (sy < 0 || sy >= fb.height()) {
      continue;
    }
    const int src_y = y / scale;
    if (src_y >= height) {
      continue;
    }
    uint8_t* row = dst + static_cast<size_t>(sy) * static_cast<size_t>(pitch);
    const uint8_t* src = rgba + static_cast<size_t>(src_y) * static_cast<size_t>(width) * 4;
    for (int x = 0; x < dw; ++x) {
      const int sx = ox + x;
      if (sx < 0 || sx >= fb.width()) {
        continue;
      }
      const int src_x = x / scale;
      if (src_x >= width) {
        continue;
      }
      std::memcpy(row + static_cast<size_t>(sx) * 4, src + static_cast<size_t>(src_x) * 4, 4);
    }
  }
}

std::string WriteVideoTest(const std::string& path, int frames, const std::string& screenshot) {
  if (frames < 1) {
    return "--video-test needs at least one frame";
  }
  if (screenshot.empty()) {
    return "--video-test needs --screenshot";
  }
  SmackerMovie movie;
  const std::string opened = movie.Open(path);
  if (!opened.empty()) {
    return opened;
  }
  int decoded = 0;
  for (int i = 0; i < frames; ++i) {
    bool done = false;
    const std::string error = movie.Next(&done);
    if (!error.empty()) {
      return error;
    }
    if (done || movie.rgba().empty()) {
      break;
    }
    const std::string out = frames == 1 ? screenshot : NumberedPng(screenshot, i);
    if (!WritePng(out, movie.width(), movie.height(), movie.rgba().data())) {
      return "could not write " + out;
    }
    ++decoded;
    if (frames > 1 && i + 1 == frames) {
      if (!WritePng(screenshot, movie.width(), movie.height(), movie.rgba().data())) {
        return "could not write " + screenshot;
      }
    }
  }
  if (decoded < 1) {
    return "smacker file produced no frames: " + path;
  }
  if (decoded < frames) {
    return "smacker file ended after " + std::to_string(decoded) + " frames";
  }
  return {};
}

}  // namespace bd
