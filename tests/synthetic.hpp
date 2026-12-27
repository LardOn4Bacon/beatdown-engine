#pragma once

// Builds tiny palette, container, RLE, and .csp files from the format specs.
// Nothing here is game data.

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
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
    for (size_t byte = 0; byte < entries[i].size(); ++byte) {
      out[static_cast<size_t>(offset) + byte] = entries[i][byte];
    }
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
    const size_t row_at = static_cast<size_t>(off_bits) + static_cast<size_t>(y) * stride;
    for (int x = 0; x < width; ++x) {
      out[row_at + static_cast<size_t>(x)] = indices[static_cast<size_t>(src * width + x)];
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

inline std::vector<uint8_t> EmptyRecord() {
  std::vector<uint8_t> record;
  record.push_back(0);
  record.push_back(0);
  return record;
}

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
  const auto blank = EmptyRecord();
  for (int i = 0; i < 768; ++i) {
    const std::vector<uint8_t>& rec = i == 0 ? painted : blank;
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

inline void PokeU16(std::vector<uint8_t>& out, size_t at, uint16_t value) {
  out[at] = static_cast<uint8_t>(value & 0xff);
  out[at + 1] = static_cast<uint8_t>((value >> 8) & 0xff);
}

inline void PokeI32(std::vector<uint8_t>& out, size_t at, int32_t value) {
  PokeU32(out, at, static_cast<uint32_t>(value));
}

inline std::vector<uint8_t> EncodeBody(int width, int height, const std::vector<int16_t>& pixels) {
  const auto record = EncodeRecord(width, height, pixels);
  return std::vector<uint8_t>(record.begin() + 2, record.end());
}

struct SynthLayer {
  uint16_t image = 0;
  int16_t yoff = 0;
  int16_t xoff = 0;
  uint8_t w = 0;
  uint8_t h = 0;
  uint8_t pass = 0;
  uint8_t light = 0;
};

struct SynthDef {
  int index = 0;
  uint8_t z = 96;
  uint16_t flags = 0;
  std::vector<SynthLayer> layers;
};

struct SynthImage {
  int w = 0;
  int h = 0;
  std::vector<int16_t> pixels;
};

struct SynthRoof {
  int32_t x0 = 0;
  int32_t y0 = 0;
  int32_t x1 = 0;
  int32_t y1 = 0;
};

struct SynthUnit {
  int slot = 0;
  uint16_t x = 0;
  uint16_t y = 0;
  uint8_t owner = 0;
  uint8_t state = 0;
  int16_t hp = 1;
  int16_t max_hp = 0;
  uint8_t type = 0;
  uint8_t facing = 0;
  uint8_t frame = 0;
  uint8_t running = 0;
  uint8_t selected = 0;
  uint8_t effect_kind = 0;
  uint8_t effect_frame = 0;
  uint8_t overlay_gate = 0;
  uint8_t order = 0;
  uint8_t behavior = 0;
  uint8_t ammo = 0;
  uint16_t cash = 0;
  uint16_t cash_cap = 0;
  uint8_t wp_count = 0;
  uint8_t wp_mode = 0;
  uint32_t waypoints[10]{};
  uint16_t waits[10]{};
};

struct SynthMap {
  uint16_t version = 10;
  uint16_t w = 1;
  uint16_t h = 1;
  std::vector<uint16_t> play;
  std::vector<SynthRoof> roofs;
  std::vector<SynthUnit> units;
  std::string tileset = "day.til";
  std::string title = "TITLE";
  std::string briefing = "BRIEF";
  bool night = false;
  bool have_settings = false;
  std::array<uint8_t, 52> settings{};
  std::vector<uint8_t> trailing;
};

inline std::vector<uint8_t> MakeCti(const std::vector<SynthDef>& defs, const std::vector<SynthImage>& images_a,
                                    const std::vector<SynthImage>* images_b) {
  std::vector<uint8_t> out(1024 * 56, 0);
  for (const SynthDef& def : defs) {
    const size_t base = static_cast<size_t>(def.index) * 56;
    out[base] = static_cast<uint8_t>(def.layers.size());
    out[base + 2] = def.z;
    PokeU16(out, base + 4, def.flags);
    for (size_t layer = 0; layer < def.layers.size() && layer < 5; ++layer) {
      const SynthLayer& item = def.layers[layer];
      const size_t at = base + 6 + layer * 10;
      PokeU16(out, at, item.image);
      PokeU16(out, at + 2, static_cast<uint16_t>(item.yoff));
      PokeU16(out, at + 4, static_cast<uint16_t>(item.xoff));
      out[at + 6] = item.w;
      out[at + 7] = item.h;
      out[at + 8] = item.pass;
      out[at + 9] = item.light;
    }
  }
  WriteU16(out, static_cast<uint16_t>(images_a.size()));
  auto write_set = [&](const std::vector<SynthImage>& images) {
    for (const SynthImage& image : images) {
      const auto body = EncodeBody(image.w, image.h, image.pixels);
      WriteU16(out, static_cast<uint16_t>(body.size()));
      out.insert(out.end(), body.begin(), body.end());
    }
  };
  write_set(images_a);
  if (images_b != nullptr) {
    write_set(*images_b);
  } else {
    write_set(images_a);
  }
  return out;
}

inline std::vector<uint8_t> MakeMap(const SynthMap& map) {
  constexpr size_t kGrid = 200 * 200;
  constexpr size_t kBefore = 6 + kGrid * 2 + 0x400 + 0x400 + 216 * 164 + 12;
  std::vector<uint8_t> out(kBefore, 0);
  PokeU16(out, 0, map.version);
  PokeU16(out, 2, map.w);
  PokeU16(out, 4, map.h);
  for (uint16_t y = 0; y < map.h; ++y) {
    for (uint16_t x = 0; x < map.w; ++x) {
      const size_t play = static_cast<size_t>(y) * map.w + x;
      const uint16_t def = play < map.play.size() ? map.play[play] : 0;
      PokeU16(out, 6 + (static_cast<size_t>(y) * 200 + x) * 2, def);
    }
  }
  const size_t roofs = 6 + kGrid * 2;
  for (size_t i = 0; i < map.roofs.size() && i < 64; ++i) {
    const size_t at = roofs + i * 16;
    PokeI32(out, at, map.roofs[i].x0);
    PokeI32(out, at + 4, map.roofs[i].y0);
    PokeI32(out, at + 8, map.roofs[i].x1);
    PokeI32(out, at + 12, map.roofs[i].y1);
  }
  const size_t units = roofs + 0x800;
  for (const SynthUnit& unit : map.units) {
    if (unit.slot < 0 || unit.slot >= 216) {
      continue;
    }
    const size_t at = units + static_cast<size_t>(unit.slot) * 164;
    PokeU16(out, at, static_cast<uint16_t>(unit.slot));
    PokeU16(out, at + 0x02, unit.x);
    PokeU16(out, at + 0x04, unit.y);
    out[at + 0x21] = unit.order;
    out[at + 0x22] = unit.state;
    out[at + 0x24] = unit.owner;
    out[at + 0x26] = unit.behavior;
    out[at + 0x2c] = unit.ammo;
    out[at + 0x2d] = unit.running;
    PokeU16(out, at + 0x30, unit.cash);
    PokeU16(out, at + 0x32, unit.cash_cap);
    PokeU16(out, at + 0x36, static_cast<uint16_t>(unit.hp));
    PokeU16(out, at + 0x38, static_cast<uint16_t>(unit.max_hp));
    out[at + 0x41] = 1;
    for (int w = 0; w < 10; ++w) {
      PokeU32(out, at + 0x44 + static_cast<size_t>(w) * 4, unit.waypoints[w]);
      PokeU16(out, at + 0x6c + static_cast<size_t>(w) * 2, unit.waits[w]);
    }
    out[at + 0x80] = unit.wp_count;
    out[at + 0x81] = unit.wp_mode;
    out[at + 0x8c] = unit.type;
    out[at + 0x8d] = unit.facing;
    out[at + 0x8f] = unit.frame;
    out[at + 0x91] = unit.overlay_gate;
    out[at + 0x92] = unit.selected;
    out[at + 0x93] = unit.effect_frame;
    out[at + 0xa0] = unit.effect_kind;
  }
  for (int slot = 0; slot < 216; ++slot) {
    bool listed = false;
    for (const SynthUnit& unit : map.units) {
      if (unit.slot == slot) {
        listed = true;
      }
    }
    if (!listed) {
      out[units + static_cast<size_t>(slot) * 164 + 0x22] = 0xFE;
    }
  }
  const size_t name_at = units + 216 * 164;
  for (size_t i = 0; i < map.tileset.size() && i < 12; ++i) {
    out[name_at + i] = static_cast<uint8_t>(map.tileset[i]);
  }
  out.push_back(static_cast<uint8_t>(map.title.size()));
  out.insert(out.end(), map.title.begin(), map.title.end());
  WriteU16(out, static_cast<uint16_t>(map.briefing.size()));
  out.insert(out.end(), map.briefing.begin(), map.briefing.end());
  std::vector<uint8_t> settings(52, 0);
  if (map.have_settings) {
    settings.assign(map.settings.begin(), map.settings.end());
  }
  if (map.night) {
    settings[0x20] = 1;
  }
  out.insert(out.end(), settings.begin(), settings.end());
  out.insert(out.end(), map.trailing.begin(), map.trailing.end());
  return out;
}

inline std::vector<uint8_t> MakeLmp(uint8_t fill, const std::vector<std::pair<int, uint8_t>>& cells) {
  std::vector<uint8_t> out(200 * 200, fill);
  for (const auto& cell : cells) {
    out[static_cast<size_t>(cell.first)] = cell.second;
  }
  return out;
}

struct Mark {
  int x = 0;
  int y = 0;
  int index = 1;
};

inline std::vector<uint8_t> MarkerFrame(int width, int height, const std::vector<Mark>& marks) {
  std::vector<int16_t> pixels(static_cast<size_t>(width * height), -1);
  for (const Mark& mark : marks) {
    pixels[static_cast<size_t>(mark.y * width + mark.x)] = static_cast<int16_t>(mark.index);
  }
  return EncodeRecord(width, height, pixels);
}

inline std::vector<uint8_t> MakeBank(const std::vector<std::pair<int, std::vector<uint8_t>>>& painted) {
  const std::vector<uint8_t> blank = EmptyRecord();
  std::vector<const std::vector<uint8_t>*> slots(768, &blank);
  for (const auto& item : painted) {
    if (item.first >= 0 && item.first < 768) {
      slots[static_cast<size_t>(item.first)] = &item.second;
    }
  }
  std::vector<uint8_t> bank;
  for (int i = 0; i < 768; ++i) {
    bank.insert(bank.end(), slots[static_cast<size_t>(i)]->begin(), slots[static_cast<size_t>(i)]->end());
  }
  return bank;
}

inline std::vector<uint8_t> MakeCsp(uint16_t group, const std::vector<std::vector<uint8_t>>& records) {
  std::vector<uint8_t> out;
  WriteU16(out, group);
  for (const std::vector<uint8_t>& record : records) {
    out.insert(out.end(), record.begin(), record.end());
  }
  return out;
}

inline std::vector<uint8_t> MakeTimingExe(const std::array<uint16_t, 13>& row0, size_t offset) {
  constexpr size_t kBytes = 18 * 13 * 2;
  std::vector<uint8_t> exe(offset + kBytes, 0);
  for (int word = 0; word < 13; ++word) {
    PokeU16(exe, offset + static_cast<size_t>(word) * 2, row0[static_cast<size_t>(word)]);
  }
  return exe;
}

inline std::vector<uint8_t> ShortGarbageExe() { return {'g', 'a', 'r', 'b', 'a', 'g', 'e'}; }

inline std::vector<uint8_t> MakeGamelt() {
  std::vector<uint8_t> out(4096, 0);
  for (int row = 0; row < 2; ++row) {
    for (int i = 0; i < 256; ++i) {
      out[static_cast<size_t>(row) * 256 + static_cast<size_t>(i)] = static_cast<uint8_t>(i);
    }
  }
  out[256 + 1] = 2;
  return out;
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
  std::filesystem::create_directories(root / "maps", ec);
  if (ec) {
    return "cannot create " + (root / "maps").string();
  }
  const std::vector<int16_t> ground = {1, 1, 2, 2, 2, 0, 1, 1};
  SynthDef tile;
  tile.layers.push_back(SynthLayer{0, 0, 0, kSampleW, kSampleH, 0, 0});
  const auto cti = MakeCti({tile}, {SynthImage{kSampleW, kSampleH, ground}}, nullptr);
  SynthMap map;
  map.w = 1;
  map.h = 1;
  map.play = {0};
  map.tileset = "day.til";
  map.title = "SAMPLE";
  map.briefing = "LINE";
  if (const std::string err = WriteBytes(root / "maps" / "day.cti", cti); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "maps" / "sample.map", MakeMap(map)); !err.empty()) {
    return err;
  }
  return {};
}

// Synthetic unit sprites for the map fixture. Not game data: one 84x90 marker,
// empty effect frames, and a timing table of chosen numbers at the file offset.
inline std::string WriteUnitDemo(const std::filesystem::path& root) {
  std::error_code ec;
  std::filesystem::create_directories(root / "res", ec);
  std::filesystem::create_directories(root / "maps", ec);
  if (ec) {
    return "cannot create unit fixture directories";
  }
  const auto marker = MarkerFrame(84, 90, {Mark{42, 70, 1}});
  const auto bank = MakeBank({{0, marker}});
  // Banks 0-41 cover gang types 0-9 and neutral types 10-17. Synthetic pixels only.
  std::vector<std::vector<uint8_t>> banks(42, bank);
  if (const std::string err = WriteBytes(root / "res" / "alforno.23", MakeContainer(banks)); !err.empty()) {
    return err;
  }
  const auto blood_px = MarkerFrame(84, 90, {Mark{0, 0, 2}});
  std::vector<std::vector<uint8_t>> blood(8, EmptyRecord());
  blood[0] = blood_px;
  if (const std::string err = WriteBytes(root / "res" / "blood.csp", MakeCsp(8, blood)); !err.empty()) {
    return err;
  }
  std::vector<std::vector<uint8_t>> pools(64, EmptyRecord());
  pools[0] = blood_px;
  if (const std::string err = WriteBytes(root / "res" / "bloodspt.csp", MakeCsp(8, pools)); !err.empty()) {
    return err;
  }
  const auto bottle = MarkerFrame(32, 35, {Mark{0, 0, 2}});
  std::vector<std::vector<uint8_t>> bottles(64, EmptyRecord());
  bottles[0] = bottle;
  if (const std::string err = WriteBytes(root / "res" / "molotov.csp", MakeCsp(8, bottles)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "beatdown.exe", ShortGarbageExe()); !err.empty()) {
    return err;
  }
  SynthMap map;
  map.w = 1;
  map.h = 1;
  map.play = {0};
  map.tileset = "day.til";
  map.title = "SAMPLE";
  map.briefing = "LINE";
  SynthUnit unit;
  unit.slot = 0;
  unit.hp = 8;
  unit.max_hp = 10;
  map.units.push_back(unit);
  if (const std::string err = WriteBytes(root / "maps" / "sample.map", MakeMap(map)); !err.empty()) {
    return err;
  }
  return {};
}

// Play-area layout for the controller fixture. The wall is a column the unit
// has to walk around. Numbers are derived in ComputePlayAim.
inline constexpr int kPlayW = 24;
inline constexpr int kPlayH = 20;
inline constexpr int kPlayUnitX = 8;
inline constexpr int kPlayUnitY = 10;
inline constexpr int kPlayGoalX = 14;
inline constexpr int kPlayGoalY = 10;
inline constexpr int kPlayWallX = 10;
inline constexpr int kPlayWallY0 = 8;
inline constexpr int kPlayWallY1 = 12;

struct PlayAim {
  int camera_x = 0;
  int camera_y = 0;
  int cursor_x = 200;
  int cursor_y = 200;
  int goal_cursor_x = 0;
  int goal_cursor_y = 0;
};

// Flat-ground placement from docs/formats (z 96, dx 9, dy 39). The engine test
// checks this against bd::PlaceUnit.
inline PlayAim ComputePlayAim() {
  const int world_x = kPlayUnitX * 33;
  const int world_y = kPlayUnitY * 33;
  const int cell_x = world_x / 33;
  const int cell_y = world_y / 33;
  const int qx = (cell_x - cell_y) * 32;
  const int qy = (cell_x + cell_y) * 24 - 96;
  const int left = qx - 9;
  const int top = qy + 39;
  const int box_x0 = left + 24;
  const int box_x1 = left + 60;
  const int box_y0 = top + 10;
  const int box_y1 = top + 71;
  PlayAim aim;
  aim.cursor_x = 200;
  aim.cursor_y = 200;
  aim.camera_x = (box_x0 + box_x1) / 2 - aim.cursor_x;
  aim.camera_y = (box_y0 + box_y1) / 2 - aim.cursor_y;
  const int goal_x = (kPlayGoalX - kPlayGoalY) * 32 + 32;
  const int goal_y = (kPlayGoalX + kPlayGoalY) * 24 + 24;
  aim.goal_cursor_x = goal_x - aim.camera_x;
  aim.goal_cursor_y = goal_y - aim.camera_y;
  return aim;
}

inline std::string WriteText(const std::filesystem::path& path, const std::string& text) {
  return WriteBytes(path, std::vector<uint8_t>(text.begin(), text.end()));
}

inline std::string WritePlayMap(const std::filesystem::path& root) {
  std::error_code ec;
  std::filesystem::create_directories(root / "maps", ec);
  if (ec) {
    return "cannot create play map directory";
  }
  const std::vector<int16_t> ground = {1, 1, 2, 2, 2, 0, 1, 1};
  std::vector<SynthDef> defs;
  auto add = [&](int index, uint16_t flags) {
    SynthDef def;
    def.index = index;
    def.z = 96;
    def.flags = flags;
    def.layers.push_back(SynthLayer{0, 0, 0, kSampleW, kSampleH, 0, 0});
    defs.push_back(def);
  };
  add(0, 0);
  add(1, 0x11);
  add(2, 0x02);
  add(3, 0x08);
  add(4, 0x10);
  add(5, 0x12);
  const auto cti = MakeCti(defs, {SynthImage{kSampleW, kSampleH, ground}}, nullptr);
  if (const std::string err = WriteBytes(root / "maps" / "day.cti", cti); !err.empty()) {
    return err;
  }
  SynthMap map;
  map.w = kPlayW;
  map.h = kPlayH;
  map.play.assign(static_cast<size_t>(kPlayW * kPlayH), 0);
  for (int y = kPlayWallY0; y <= kPlayWallY1; ++y) {
    map.play[static_cast<size_t>(y * kPlayW + kPlayWallX)] = 1;
  }
  map.play[0] = 2;
  map.play[1] = 3;
  map.play[static_cast<size_t>(kPlayW)] = 4;
  map.play[static_cast<size_t>(kPlayW + 1)] = 5;
  map.tileset = "day.til";
  map.title = "PLAY";
  map.briefing = "MOVE";
  SynthUnit unit;
  unit.slot = 0;
  unit.x = static_cast<uint16_t>(kPlayUnitX * 33);
  unit.y = static_cast<uint16_t>(kPlayUnitY * 33);
  unit.hp = 10;
  unit.max_hp = 10;
  map.units.push_back(unit);
  if (const std::string err = WriteBytes(root / "maps" / "play.map", MakeMap(map)); !err.empty()) {
    return err;
  }
  const PlayAim aim = ComputePlayAim();
  if (const std::string err = WriteText(root / "play-camera.txt", std::to_string(aim.camera_x) + "," + std::to_string(aim.camera_y) + "\n");
      !err.empty()) {
    return err;
  }
  std::ostringstream select;
  select << "# synthetic controller script\n"
         << "0 cursor " << aim.cursor_x << " " << aim.cursor_y << "\n"
         << "0 button a down\n"
         << "16 button a up\n";
  if (const std::string err = WriteText(root / "select.txt", select.str()); !err.empty()) {
    return err;
  }
  std::ostringstream path;
  path << select.str() << "32 cursor " << aim.goal_cursor_x << " " << aim.goal_cursor_y << "\n"
       << "32 button x down\n"
       << "48 button x up\n";
  if (const std::string err = WriteText(root / "path.txt", path.str()); !err.empty()) {
    return err;
  }
  return {};
}

inline void BoxCenter(int cell_x, int cell_y, int& x, int& y) {
  const int left = (cell_x - cell_y) * 32 - 9;
  const int top = (cell_x + cell_y) * 24 - 96 + 39;
  x = left + 42;
  y = top + 40;
}

inline std::string WriteFightFixtures(const std::filesystem::path& root) {
  std::error_code ec;
  std::filesystem::create_directories(root / "maps", ec);
  if (ec) {
    return "cannot create fight map directory";
  }
  auto open_map = [](const std::string& title) {
    SynthMap map;
    map.w = kPlayW;
    map.h = kPlayH;
    map.play.assign(static_cast<size_t>(kPlayW * kPlayH), 0);
    map.tileset = "day.til";
    map.title = title;
    map.briefing = "FIGHT";
    return map;
  };
  auto put = [](SynthUnit& unit, int slot, int cell_x, int cell_y, int owner, int type, int hp, int max_hp) {
    unit.slot = slot;
    unit.x = static_cast<uint16_t>(cell_x * 33);
    unit.y = static_cast<uint16_t>(cell_y * 33);
    unit.owner = static_cast<uint8_t>(owner);
    unit.type = static_cast<uint8_t>(type);
    unit.hp = static_cast<int16_t>(hp);
    unit.max_hp = static_cast<int16_t>(max_hp);
  };
  int ax = 0;
  int ay = 0;
  BoxCenter(kPlayUnitX, kPlayUnitY, ax, ay);
  const int camera_x = ax - 200;
  const int camera_y = ay - 200;
  const std::string camera = std::to_string(camera_x) + "," + std::to_string(camera_y) + "\n";

  SynthMap kill = open_map("KILL");
  SynthUnit queen;
  put(queen, 0, kPlayUnitX, kPlayUnitY, 0, 2, 180, 180);
  SynthUnit thug;
  put(thug, 32, kPlayUnitX + 1, kPlayUnitY, 1, 7, 10, 100);
  kill.units = {queen, thug};
  if (const std::string err = WriteBytes(root / "maps" / "kill.map", MakeMap(kill)); !err.empty()) {
    return err;
  }
  int ex = 0;
  int ey = 0;
  BoxCenter(kPlayUnitX + 1, kPlayUnitY, ex, ey);
  const int enemy_x = ex - camera_x;
  const int enemy_y = ey - camera_y;
  std::ostringstream kill_script;
  kill_script << "0 cursor 200 200\n0 button a down\n32 button a up\n48 cursor " << enemy_x << " " << enemy_y
              << "\n48 button x down\n64 button x up\n";
  if (const std::string err = WriteText(root / "kill.txt", kill_script.str()); !err.empty()) {
    return err;
  }

  SynthMap bomb = open_map("BOMB");
  SynthUnit ill;
  put(ill, 0, kPlayUnitX, kPlayUnitY, 0, 3, 80, 80);
  SynthUnit victim;
  put(victim, 132, kPlayUnitX + 3, kPlayUnitY, 4, 11, 40, 60);
  victim.order = 11;
  bomb.units = {ill, victim};
  if (const std::string err = WriteBytes(root / "maps" / "molotov.map", MakeMap(bomb)); !err.empty()) {
    return err;
  }
  BoxCenter(kPlayUnitX + 3, kPlayUnitY, ex, ey);
  std::ostringstream bomb_script;
  bomb_script << "0 cursor 200 200\n0 button a down\n32 button a up\n48 cursor " << (ex - camera_x) << " "
              << (ey - camera_y) << "\n48 button x down\n64 button x up\n";
  if (const std::string err = WriteText(root / "molotov.txt", bomb_script.str()); !err.empty()) {
    return err;
  }

  SynthMap ai = open_map("AI");
  SynthUnit player;
  put(player, 0, kPlayUnitX, kPlayUnitY, 0, 9, 130, 130);
  player.ammo = 20;
  SynthUnit rival;
  put(rival, 32, kPlayUnitX + 2, kPlayUnitY, 1, 9, 130, 130);
  ai.units = {player, rival};
  if (const std::string err = WriteBytes(root / "maps" / "ai.map", MakeMap(ai)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteText(root / "ai.txt", "0 cursor 200 200\n16 cursor 200 200\n"); !err.empty()) {
    return err;
  }

  SynthMap economy = open_map("CASH");
  SynthUnit ped;
  put(ped, 128, kPlayUnitX, kPlayUnitY, 4, 11, 60, 60);
  ped.cash = 10;
  ped.cash_cap = 100;
  economy.units = {ped};
  if (const std::string err = WriteBytes(root / "maps" / "economy.map", MakeMap(economy)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteText(root / "economy.txt", "0 cursor 200 200\n"); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteText(root / "fight-camera.txt", camera); !err.empty()) {
    return err;
  }

  SynthMap group = open_map("GROUP");
  SynthUnit g0;
  SynthUnit g1;
  SynthUnit g2;
  SynthUnit foe;
  put(g0, 0, 3, 5, 0, 7, 100, 100);
  put(g1, 1, 3, 8, 0, 7, 100, 100);
  put(g2, 2, 7, 5, 0, 7, 100, 100);
  put(foe, 32, 4, 5, 1, 7, 200, 200);
  group.units = {g0, g1, g2, foe};
  if (const std::string err = WriteBytes(root / "maps" / "group.map", MakeMap(group)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteText(root / "group.txt", "0 select 0,1,2\n0 attack 32\n"); !err.empty()) {
    return err;
  }
  return {};
}

// Campaign and skirmish fixtures. Synthetic maps only. m1 is won when red
// stands on (3,3), which is where the player starts, so the first 16 ms tick
// reaches. m2 is lost when yellow stands on (4,2).
inline std::string WriteCampaignFixtures(const std::filesystem::path& root) {
  std::error_code ec;
  std::filesystem::create_directories(root / "res", ec);
  std::filesystem::create_directories(root / "maps", ec);
  if (ec) {
    return "cannot create campaign fixture directories";
  }
  auto person = [](int slot, int cell_x, int cell_y, int owner, int hp, int cash) {
    SynthUnit unit;
    unit.slot = slot;
    unit.x = static_cast<uint16_t>(cell_x * 33);
    unit.y = static_cast<uint16_t>(cell_y * 33);
    unit.owner = static_cast<uint8_t>(owner);
    unit.hp = static_cast<int16_t>(hp);
    unit.max_hp = static_cast<int16_t>(hp);
    unit.cash = static_cast<uint16_t>(cash);
    unit.type = 9;
    return unit;
  };
  auto grid = [](SynthMap& map, const char* title, const char* briefing) {
    map.w = 8;
    map.h = 6;
    map.play.assign(static_cast<size_t>(map.w * map.h), 0);
    map.tileset = "day.til";
    map.title = title;
    map.briefing = briefing;
    map.have_settings = true;
  };

  SynthMap first;
  grid(first, "M1 REACH", "REACH THE CELL");
  first.settings[0x1a] = 0;
  first.settings[0x1b] = 3;
  first.settings[0x1c] = 3;
  first.units.push_back(person(0, 3, 3, 0, 40, 25));

  SynthMap second;
  grid(second, "M2 DEFEND", "KEEP THEM OUT");
  second.settings[0x1a] = 1;
  second.settings[0x1b] = 4;
  second.settings[0x1c] = 2;
  second.units.push_back(person(0, 2, 2, 0, 40, 10));
  second.units.push_back(person(32, 4, 2, 1, 40, 5));

  SynthMap mp;
  grid(mp, "MP SKIRMISH", "SKIRMISH");
  mp.settings[0x00] = 1;
  mp.settings[0x03] = 1;
  mp.units.push_back(person(0, 2, 2, 0, 40, 0));
  mp.units.push_back(person(32, 5, 2, 1, 40, 0));

  // Close gunmen so --ai-player can finish a fight. Blue and green exist so
  // --skirmish-opponents 1 deletes them. Cash and ammo differ per gang.
  auto fighter = [&](int slot, int cell_x, int cell_y, int owner, int hp, int ammo, int cash) {
    SynthUnit unit = person(slot, cell_x, cell_y, owner, hp, cash);
    unit.type = 9;
    unit.ammo = static_cast<uint8_t>(ammo);
    return unit;
  };
  SynthMap fight;
  grid(fight, "MP FIGHT", "SKIRMISH");
  fight.settings[0x00] = 1;
  fight.settings[0x02] = 1;
  fight.settings[0x03] = 1;
  fight.settings[0x04] = 1;
  fight.settings[0x05] = 1;
  fight.units.push_back(fighter(0, 2, 2, 0, 12, 5, 4000));
  fight.units.push_back(fighter(32, 3, 2, 1, 12, 9, 3700));
  fight.units.push_back(fighter(64, 6, 4, 2, 40, 1, 100));
  fight.units.push_back(fighter(96, 6, 5, 3, 40, 2, 200));
  SynthUnit neutral = person(128, 2, 5, 4, 30, 15);
  neutral.type = 11;
  fight.units.push_back(neutral);

  if (const std::string err = WriteBytes(root / "maps" / "m1.map", MakeMap(first)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "maps" / "m2.map", MakeMap(second)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "maps" / "mp1.map", MakeMap(mp)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteBytes(root / "maps" / "mpfight.map", MakeMap(fight)); !err.empty()) {
    return err;
  }

  // Four gangs, no routes, 17 cells (561 px) apart. The 350 px scan cannot see
  // across that gap. Computer opponents have to seek or the match never ends.
  SynthMap far;
  far.w = 58;
  far.h = 8;
  far.play.assign(static_cast<size_t>(far.w * far.h), 0);
  far.tileset = "day.til";
  far.title = "MP FAR";
  far.briefing = "SKIRMISH";
  far.have_settings = true;
  far.settings[0x00] = 1;
  far.settings[0x02] = 1;
  far.settings[0x03] = 1;
  far.settings[0x04] = 1;
  far.settings[0x05] = 1;
  far.units.push_back(fighter(0, 2, 3, 0, 12, 0, 0));
  far.units.push_back(fighter(32, 19, 3, 1, 12, 0, 0));
  far.units.push_back(fighter(64, 36, 3, 2, 12, 0, 0));
  far.units.push_back(fighter(96, 53, 3, 3, 12, 0, 0));
  if (const std::string err = WriteBytes(root / "maps" / "mpfar.map", MakeMap(far)); !err.empty()) {
    return err;
  }

  // Four gangs of four. An idle player leaves wounded computer gangs
  // outnumbered, which used to regroup forever. See docs/engine/skirmish-ai.md.
  SynthMap pack;
  pack.w = 64;
  pack.h = 24;
  pack.play.assign(static_cast<size_t>(pack.w * pack.h), 0);
  pack.tileset = "day.til";
  pack.title = "MP PACK";
  pack.briefing = "SKIRMISH";
  pack.have_settings = true;
  pack.settings[0x00] = 1;
  pack.settings[0x02] = 1;
  pack.settings[0x03] = 1;
  pack.settings[0x04] = 1;
  pack.settings[0x05] = 1;
  const int pack_origin[4][2] = {{2, 3}, {22, 3}, {42, 3}, {22, 20}};
  for (int gang = 0; gang < 4; ++gang) {
    for (int i = 0; i < 4; ++i) {
      pack.units.push_back(fighter(gang * 32 + i, pack_origin[gang][0] + (i % 2), pack_origin[gang][1] + (i / 2), gang,
                                   12, 8, 0));
    }
  }
  if (const std::string err = WriteBytes(root / "maps" / "mppack.map", MakeMap(pack)); !err.empty()) {
    return err;
  }
  if (const std::string err = WriteText(root / "res" / "beatdown.cfg",
                                        "[SYSTEM]\r\nDisplayFPS=1\r\nCampaign=beatdown.cpg\r\n");
      !err.empty()) {
    return err;
  }
  if (const std::string err = WriteText(root / "res" / "beatdown.cpg",
                                        "[CAMPAIGN]\r\nnumMission=99\r\nm1=maps/m1.map\r\nm2=maps/m2.map\r\n");
      !err.empty()) {
    return err;
  }
  return {};
}

} // namespace synthetic
