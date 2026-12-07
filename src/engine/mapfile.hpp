#pragma once

#include "engine/result.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Mission map, light map, and lookup tables (docs/formats/map.md, lmp.md, lut.md).

inline constexpr int kMapGrid = 200;
inline constexpr int kMapRoofs = 64;
inline constexpr int kMapRooms = 60;
inline constexpr int kMapUnits = 216;
inline constexpr int kMapUnitBytes = 164;
inline constexpr int kMapSettingsBytes = 52;
inline constexpr int kGameltRows = 16;
inline constexpr int kGameltBytes = kGameltRows * 256;
inline constexpr int kGametrBytes = 256 * 256;
inline constexpr int kLightBytes = kMapGrid * kMapGrid;

struct CellRect {
  int32_t x0 = 0;
  int32_t y0 = 0;
  int32_t x1 = 0;
  int32_t y1 = 0;
};

struct RoomRect {
  CellRect box;
  uint8_t kind = 0;
};

struct MapUnit {
  uint16_t id = 0;
  uint16_t x = 0;
  uint16_t y = 0;
  // +0x21 order. docs/rules/ai.md.
  uint8_t order = 0;
  // +0x22 action. 0 idle, 1-2 walk, 3-4 attack, 0x16 hit, 0x17-0x18 dead, 0xFE unused.
  uint8_t state = 0;
  uint8_t owner = 0;
  // +0x26 behaviour. docs/rules/ai.md: 4 selects a john in shipped maps.
  uint8_t behavior = 0;
  // +0x2c ammo.
  uint8_t ammo = 0;
  uint8_t running = 0;
  // +0x30 cash, +0x32 cap. docs/rules/economy.md.
  uint16_t cash = 0;
  uint16_t cash_cap = 0;
  uint8_t atk_bonus = 0;
  uint8_t def_bonus = 0;
  int16_t hp = 0;
  int16_t max_hp = 0;
  // +0x41 ping-pong direction. docs/rules/ai.md.
  uint8_t wp_dir = 1;
  uint32_t waypoints[10]{};
  uint16_t waits[10]{};
  uint8_t wp_count = 0;
  // +0x81: 0 loop, 1 ping-pong.
  uint8_t wp_mode = 0;
  uint8_t type = 0;
  uint8_t facing = 0;
  uint8_t frame = 0;
  uint8_t selected = 0;
  uint8_t effect_kind = 0;
  uint8_t effect_frame = 0;
  uint8_t overlay = 0;
  // +0x91. The spec says an extra sprite is drawn when this is not 0. Not decoded yet.
  uint8_t overlay_gate = 0;
  bool used = false;
};

struct MissionMap {
  uint16_t version = 0;
  uint16_t width = 0;
  uint16_t height = 0;
  std::vector<uint16_t> cells;
  std::vector<CellRect> roofs;
  std::vector<RoomRect> rooms;
  std::vector<MapUnit> units;
  std::string tileset;
  std::string title;
  std::string briefing;
  std::array<uint8_t, kMapSettingsBytes> settings{};
  bool night = false;
  size_t trailing = 0;

  uint16_t Cell(int x, int y) const { return cells[static_cast<size_t>(y) * kMapGrid + static_cast<size_t>(x)]; }
};

struct LightMap {
  std::vector<uint8_t> level;

  uint8_t At(int x, int y) const { return level[static_cast<size_t>(y) * kMapGrid + static_cast<size_t>(x)]; }
};

struct GameLt {
  std::array<uint8_t, kGameltBytes> bytes{};

  const uint8_t* Row(int row) const { return bytes.data() + static_cast<size_t>(row) * 256; }
};

struct GameTr {
  std::array<uint8_t, kGametrBytes> bytes{};
};

Result<MissionMap> ParseMap(const uint8_t* data, size_t size);
Result<LightMap> ParseLmp(const uint8_t* data, size_t size);
Result<GameLt> ParseGamelt(const uint8_t* data, size_t size);
Result<GameTr> ParseGametr(const uint8_t* data, size_t size);

// "LA.til" drops the 4-character extension and becomes "LA.cti".
Result<std::string> TilesetFileName(const std::string& tileset_field);
// "M1.map" becomes "M1.lmp".
Result<std::string> LightMapFileName(const std::string& map_filename);

} // namespace bd
