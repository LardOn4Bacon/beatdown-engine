#pragma once

// Builds tiny palette, container, RLE, and .csp files from the format specs.
// Nothing here is game data.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace synthetic {

struct Rgb {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
};

inline void WriteU16(std::vector<uint8_t>& out, uint16_t value) {
  out.push_back(static_cast<uint8_t>(value & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
}

inline void WriteU32(std::vector<uint8_t>& out, uint32_t value) {
  out.push_back(static_cast<uint8_t>(value & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 16) & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 24) & 0xff));
}

inline void PokeU32(std::vector<uint8_t>& out, size_t at, uint32_t value) {
  out[at] = static_cast<uint8_t>(value & 0xff);
  out[at + 1] = static_cast<uint8_t>((value >> 8) & 0xff);
  out[at + 2] = static_cast<uint8_t>((value >> 16) & 0xff);
  out[at + 3] = static_cast<uint8_t>((value >> 24) & 0xff);
}

inline std::vector<uint8_t> MakeContainer(const std::vector<std::vector<uint8_t>>& entries) {
  size_t total = 0;
  for (const auto& entry : entries) {
    total += entry.size();
  }
  std::vector<uint8_t> out(0x408 + total, 0);
  PokeU32(out, 0, 0x408);
  PokeU32(out, 4, static_cast<uint32_t>(entries.size()));
  uint32_t offset = 0x408;
  for (size_t i = 0; i < entries.size(); ++i) {
    PokeU32(out, 8 + i * 4, static_cast<uint32_t>(entries[i].size()));
    PokeU32(out, 0x208 + i * 4, offset);
    std::copy(entries[i].begin(), entries[i].end(), out.begin() + offset);
    offset += static_cast<uint32_t>(entries[i].size());
  }
  return out;
}

inline std::vector<uint8_t> MakeBmp(int width, int height, const std::vector<Rgb>& colors,
                                    const std::vector<uint8_t>& indices) {
  const uint32_t used = colors.size() == 256 ? 0u : static_cast<uint32_t>(colors.size());
  const uint32_t palette_bytes = static_cast<uint32_t>(colors.size()) * 4u;
  const uint32_t stride = (static_cast<uint32_t>(width) + 3u) & ~3u;
  const uint32_t pixels = stride * static_cast<uint32_t>(height);
  const uint32_t off_bits = 14u + 40u + palette_bytes;
  const uint32_t file_size = off_bits + pixels;
  std::vector<uint8_t> out(file_size, 0);
  out[0] = 'B';
  out[1] = 'M';
  PokeU32(out, 2, file_size);
  PokeU32(out, 10, off_bits);
  PokeU32(out, 14, 40);
  PokeU32(out, 18, static_cast<uint32_t>(width));
  PokeU32(out, 22, static_cast<uint32_t>(height));
  out[26] = 1;
  out[28] = 8;
  PokeU32(out, 34, pixels);
  PokeU32(out, 46, used);
  for (size_t i = 0; i < colors.size(); ++i) {
    const size_t at = 54 + i * 4;
    out[at] = colors[i].b;
    out[at + 1] = colors[i].g;
    out[at + 2] = colors[i].r;
  }
  for (int y = 0; y < height; ++y) {
    const int src = height - 1 - y;
    uint8_t* row = out.data() + off_bits + static_cast<size_t>(y) * stride;
    for (int x = 0; x < width; ++x) {
      row[x] = indices[static_cast<size_t>(src * width + x)];
    }
  }
  return out;
}

inline void EncodeRow(std::vector<uint8_t>& stream, const int16_t* row, int width) {
  int i = 0;
  while (i < width) {
    if (row[i] < 0) {
      int n = 0;
      while (i + n < width && row[i + n] < 0 && n < 127) {
        ++n;
      }
      stream.push_back(static_cast<uint8_t>(0x80 | n));
      i += n;
    } else {
      int n = 0;
      while (i + n < width && row[i + n] >= 0 && n < 127) {
        ++n;
      }
      stream.push_back(static_cast<uint8_t>(n));
      for (int k = 0; k < n; ++k) {
        stream.push_back(static_cast<uint8_t>(row[i + k]));
      }
      i += n;
    }
  }
  stream.push_back(0);
}

inline std::vector<uint8_t> EncodeRecord(int width, int height, const std::vector<int16_t>& pixels) {
  std::vector<uint8_t> streams;
  std::vector<uint16_t> offsets(static_cast<size_t>(height));
  for (int y = 0; y < height; ++y) {
    offsets[static_cast<size_t>(y)] = static_cast<uint16_t>(streams.size());
    EncodeRow(streams, pixels.data() + static_cast<size_t>(y * width), width);
  }
  std::vector<uint8_t> body;
  for (uint16_t offset : offsets) {
    WriteU16(body, offset);
  }
  body.insert(body.end(), streams.begin(), streams.end());
  std::vector<uint8_t> record;
  WriteU16(record, static_cast<uint16_t>(body.size()));
  record.insert(record.end(), body.begin(), body.end());
  return record;
}

inline std::vector<uint8_t> EmptyRecord() { return {0x00, 0x00}; }

inline std::vector<Rgb> GamePalette() {
  std::vector<Rgb> colors(256, Rgb{0, 0, 0});
  colors[1] = Rgb{220, 20, 20};
  colors[2] = Rgb{20, 180, 40};
  colors[255] = Rgb{255, 255, 255};
  return colors;
}

inline std::vector<Rgb> OtherPalette() {
  std::vector<Rgb> colors(256, Rgb{0, 0, 0});
  colors[1] = Rgb{10, 10, 220};
  colors[2] = Rgb{180, 180, 20};
  colors[255] = Rgb{255, 255, 255};
  return colors;
}

inline constexpr int kSampleW = 4;
inline constexpr int kSampleH = 2;

inline std::vector<int16_t> SampleFrame0() { return {1, 1, 2, 2, 2, 0, 1, -1}; }
inline std::vector<int16_t> SampleFrame1() { return {2, 2, 2, 2, 1, 1, 1, 1}; }
inline std::vector<int16_t> SampleFrame3() { return {0, 1, 0, 2, 2, 2, 1, 1}; }

inline std::vector<uint8_t> SampleDat() {
  const std::vector<uint8_t> image = {1, 2, 1, 2};
  const auto other = MakeBmp(2, 2, OtherPalette(), image);
  const auto game = MakeBmp(2, 2, GamePalette(), image);
  return MakeContainer({other, other, other, other, game});
}

inline std::vector<uint8_t> SampleCsp() {
  const auto a = EncodeRecord(kSampleW, kSampleH, SampleFrame0());
  const auto b = EncodeRecord(kSampleW, kSampleH, SampleFrame1());
  const auto c = EmptyRecord();
  const auto d = EncodeRecord(kSampleW, kSampleH, SampleFrame3());
  std::vector<uint8_t> out;
  WriteU16(out, 2);
  out.insert(out.end(), a.begin(), a.end());
  out.insert(out.end(), b.begin(), b.end());
  out.insert(out.end(), c.begin(), c.end());
  out.insert(out.end(), d.begin(), d.end());
  return out;
}

inline std::vector<uint8_t> SampleBankContainer() {
  std::vector<uint8_t> bank;
  const auto painted = EncodeRecord(kSampleW, kSampleH, SampleFrame0());
  for (int i = 0; i < 768; ++i) {
    const auto& rec = i == 0 ? painted : EmptyRecord();
    bank.insert(bank.end(), rec.begin(), rec.end());
  }
  return MakeContainer({bank});
}

inline std::string WriteBytes(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    return "cannot write " + path.string();
  }
  out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (!out) {
    return "cannot write " + path.string();
  }
  return {};
}

inline std::string WriteSampleTree(const std::filesystem::path& root) {
  std::error_code ec;
  std::filesystem::create_directories(root / "res", ec);
  if (ec) {
    return "cannot create " + (root / "res").string();
  }
  if (const std::string err = WriteBytes(root / "BEATDOWN.DAT", SampleDat()); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "res" / "Sample.CSP", SampleCsp()); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "res" / "Sample.23", SampleBankContainer()); !err.empty()) {
    return err;
  }
  return {};
}

} // namespace synthetic
