#include "engine/pcm.hpp"

#include "engine/binary.hpp"
#include "engine/datadir.hpp"
#include "engine/vendor_dec.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace bd {
namespace {

bool Tag(const uint8_t* data, size_t size, size_t at, const char* text) {
  const size_t n = std::strlen(text);
  if (at > size || size - at < n) {
    return false;
  }
  return std::memcmp(data + at, text, n) == 0;
}

std::string KindOf(const std::string& name) {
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

}  // namespace

std::string ReadWav(const uint8_t* data, size_t size, PcmBuffer& out) {
  out = {};
  if (!Tag(data, size, 0, "RIFF") || !Tag(data, size, 8, "WAVE")) {
    return "not a PCM WAV";
  }
  bool have_fmt = false;
  uint16_t format = 0;
  uint16_t channels = 0;
  uint32_t rate = 0;
  uint16_t bits = 0;
  size_t data_at = 0;
  size_t data_n = 0;
  size_t at = 12;
  while (at + 8 <= size) {
    const char* id = reinterpret_cast<const char*>(data + at);
    uint32_t chunk = 0;
    if (!ReadU32(data, size, at + 4, chunk)) {
      return "WAV chunk size could not be read";
    }
    const size_t body = at + 8;
    if (body > size || size - body < chunk) {
      return "WAV chunk runs past the end of the file";
    }
    if (std::memcmp(id, "fmt ", 4) == 0) {
      if (chunk < 16) {
        return "WAV fmt chunk is short";
      }
      if (!ReadU16(data, size, body, format) || !ReadU16(data, size, body + 2, channels) ||
          !ReadU32(data, size, body + 4, rate) || !ReadU16(data, size, body + 14, bits)) {
        return "WAV fmt chunk could not be read";
      }
      have_fmt = true;
    } else if (std::memcmp(id, "data", 4) == 0 && data_n == 0) {
      data_at = body;
      data_n = chunk;
    }
    at = body + chunk + (chunk & 1u);
  }
  if (!have_fmt || data_n == 0) {
    return "WAV is missing fmt or data";
  }
  if (format != 1) {
    return "WAV is not PCM";
  }
  if (channels != 1 && channels != 2) {
    return "WAV channel count is not 1 or 2";
  }
  if (bits != 8 && bits != 16) {
    return "WAV is not 8-bit or 16-bit PCM";
  }
  if (rate < 1000 || rate > 192000) {
    return "WAV sample rate is out of range";
  }
  const size_t stride = static_cast<size_t>(channels) * (bits / 8);
  if (stride == 0 || data_n < stride) {
    return "WAV data is empty";
  }
  const size_t frames = data_n / stride;
  out.rate = static_cast<int>(rate);
  out.channels = channels;
  out.samples.resize(frames * channels);
  for (size_t i = 0; i < frames; ++i) {
    for (uint16_t c = 0; c < channels; ++c) {
      const size_t off = data_at + (i * channels + c) * (bits / 8);
      int16_t sample = 0;
      if (bits == 8) {
        sample = static_cast<int16_t>((static_cast<int>(data[off]) - 128) << 8);
      } else {
        uint16_t raw = 0;
        if (!ReadU16(data, size, off, raw)) {
          return "WAV sample could not be read";
        }
        sample = static_cast<int16_t>(raw);
      }
      out.samples[i * channels + c] = sample;
    }
  }
  return {};
}

std::string WriteWav(const std::string& path, const PcmBuffer& pcm) {
  if (pcm.channels != 1 && pcm.channels != 2) {
    return "WAV write needs 1 or 2 channels";
  }
  if (pcm.rate < 1000 || pcm.frames() < 1) {
    return "WAV write is empty";
  }
  const uint32_t data_bytes = static_cast<uint32_t>(pcm.samples.size() * 2);
  const uint32_t riff_size = 36 + data_bytes;
  std::vector<uint8_t> bytes(44 + data_bytes);
  auto put = [&](size_t at, const char* text) { std::memcpy(bytes.data() + at, text, 4); };
  auto u16 = [&](size_t at, uint16_t v) {
    bytes[at] = static_cast<uint8_t>(v & 0xff);
    bytes[at + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
  };
  auto u32 = [&](size_t at, uint32_t v) {
    bytes[at] = static_cast<uint8_t>(v & 0xff);
    bytes[at + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
    bytes[at + 2] = static_cast<uint8_t>((v >> 16) & 0xff);
    bytes[at + 3] = static_cast<uint8_t>((v >> 24) & 0xff);
  };
  put(0, "RIFF");
  u32(4, riff_size);
  put(8, "WAVE");
  put(12, "fmt ");
  u32(16, 16);
  u16(20, 1);
  u16(22, static_cast<uint16_t>(pcm.channels));
  u32(24, static_cast<uint32_t>(pcm.rate));
  u32(28, static_cast<uint32_t>(pcm.rate) * static_cast<uint32_t>(pcm.channels) * 2u);
  u16(32, static_cast<uint16_t>(pcm.channels * 2));
  u16(34, 16);
  put(36, "data");
  u32(40, data_bytes);
  for (size_t i = 0; i < pcm.samples.size(); ++i) {
    const uint16_t raw = static_cast<uint16_t>(pcm.samples[i]);
    bytes[44 + i * 2] = static_cast<uint8_t>(raw & 0xff);
    bytes[44 + i * 2 + 1] = static_cast<uint8_t>((raw >> 8) & 0xff);
  }
  std::FILE* file = std::fopen(path.c_str(), "wb");
  if (file == nullptr) {
    return "could not write " + path;
  }
  const size_t wrote = std::fwrite(bytes.data(), 1, bytes.size(), file);
  std::fclose(file);
  if (wrote != bytes.size()) {
    return "short write " + path;
  }
  return {};
}

std::string LoadPcmBytes(const uint8_t* data, size_t size, const std::string& kind, PcmBuffer& out) {
  out = {};
  if (kind == "wav") {
    return ReadWav(data, size, out);
  }
  if (kind != "ogg" && kind != "flac") {
    return "music file is not wav, ogg, or flac";
  }
  int channels = 0;
  int rate = 0;
  short* samples = nullptr;
  const int frames = kind == "ogg" ? bd_decode_vorbis(data, static_cast<int>(size), &channels, &rate, &samples)
                                   : bd_decode_flac(data, static_cast<int>(size), &channels, &rate, &samples);
  if (frames < 0 || samples == nullptr) {
    return kind == "ogg" ? "Ogg Vorbis decode failed" : "FLAC decode failed";
  }
  const int64_t cap = static_cast<int64_t>(rate) * 20 * 60;
  if (rate < 1000 || frames > cap) {
    bd_free_samples(samples);
    return kind == "ogg" ? "Ogg Vorbis decode failed" : "FLAC decode failed";
  }
  out.rate = rate;
  out.channels = channels;
  out.samples.assign(samples, samples + static_cast<size_t>(frames) * static_cast<size_t>(channels));
  bd_free_samples(samples);
  return {};
}

std::string LoadPcmFile(const std::string& path, PcmBuffer& out) {
  const FileBytes file = ReadFileBytes(path);
  if (!file.error.empty()) {
    return file.error;
  }
  const std::string kind = KindOf(path);
  return LoadPcmBytes(file.bytes.data(), file.bytes.size(), kind, out);
}

}  // namespace bd
