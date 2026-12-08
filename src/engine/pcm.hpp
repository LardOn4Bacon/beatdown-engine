#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Interleaved PCM. WAV files in the container are standard PCM, mono or
// stereo (docs/formats/sprite-container.md). 8-bit and 16-bit are the PCM
// widths a standard WAV uses. Other encodings are rejected.

struct PcmBuffer {
  int rate = 0;
  int channels = 0;
  std::vector<int16_t> samples;

  int frames() const {
    if (channels <= 0) {
      return 0;
    }
    return static_cast<int>(samples.size() / static_cast<size_t>(channels));
  }
};

std::string ReadWav(const uint8_t* data, size_t size, PcmBuffer& out);
std::string WriteWav(const std::string& path, const PcmBuffer& pcm);

// .wav, .ogg (Vorbis), or .flac. A bad file is an error string, not a throw.
std::string LoadPcmFile(const std::string& path, PcmBuffer& out);
std::string LoadPcmBytes(const uint8_t* data, size_t size, const std::string& kind, PcmBuffer& out);

}  // namespace bd
