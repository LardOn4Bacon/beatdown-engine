#include "engine/mapfile.hpp"

#include "engine/binary.hpp"

#include <cstring>
#include <string>

namespace bd {
namespace {

constexpr size_t kGridBytes = static_cast<size_t>(kMapGrid) * kMapGrid * 2;
constexpr size_t kUnitBytes = static_cast<size_t>(kMapUnits) * kMapUnitBytes;
constexpr size_t kBeforeStrings = 6 + kGridBytes + 0x400 + 0x400 + kUnitBytes + 12;

bool Need(const uint8_t* data, size_t size, size_t at, size_t count, const char* what, std::string& error) {
  if (data == nullptr || at > size || count > size - at) {
    error = std::string(what) + " extends outside the file";
    return false;
  }
  return true;
}

std::string CStringField(const uint8_t* data, size_t count) {
  size_t n = 0;
  while (n < count && data[n] != 0) {
    ++n;
  }
  return std::string(reinterpret_cast<const char*>(data), n);
}

Result<std::string> DropExtension(const std::string& name, const char* suffix, const char* what) {
  if (name.size() < 4) {
    return Result<std::string>::Fail(std::string(what) + " is shorter than a 4-character extension");
  }
  return Result<std::string>::Success(name.substr(0, name.size() - 4) + suffix);
}

} // namespace

Result<std::string> TilesetFileName(const std::string& tileset_field) {
  return DropExtension(tileset_field, ".cti", "tileset name");
}

Result<std::string> LightMapFileName(const std::string& map_filename) {
  std::string base = map_filename;
  const size_t slash = base.find_last_of("/\\");
  if (slash != std::string::npos) {
    base = base.substr(slash + 1);
  }
  return DropExtension(base, ".lmp", "map file name");
}

Result<MissionMap> ParseMap(const uint8_t* data, size_t size) {
  std::string error;
  if (!Need(data, size, 0, kBeforeStrings, "map", error)) {
    return Result<MissionMap>::Fail(error);
  }
  MissionMap map;
  if (!ReadU16(data, size, 0, map.version) || !ReadU16(data, size, 2, map.width) ||
      !ReadU16(data, size, 4, map.height)) {
    return Result<MissionMap>::Fail("map header could not be read");
  }
  if (map.width > kMapGrid || map.height > kMapGrid) {
    return Result<MissionMap>::Fail("map play area " + std::to_string(map.width) + "x" + std::to_string(map.height) +
                                   " is outside the 200x200 grid");
  }

  map.cells.resize(static_cast<size_t>(kMapGrid) * kMapGrid);
  for (size_t i = 0; i < map.cells.size(); ++i) {
    uint16_t def = 0;
    if (!ReadU16(data, size, 6 + i * 2, def)) {
      return Result<MissionMap>::Fail("map cell grid could not be read");
    }
    if (def >= 1024) {
      return Result<MissionMap>::Fail("map cell " + std::to_string(i) + " tile " + std::to_string(def) +
                                     " is outside the 1024 tile definitions");
    }
    map.cells[i] = def;
  }

  const size_t roofs_at = 6 + kGridBytes;
  for (int i = 0; i < kMapRoofs; ++i) {
    const size_t at = roofs_at + static_cast<size_t>(i) * 16;
    CellRect rect;
    if (!ReadI32(data, size, at, rect.x0) || !ReadI32(data, size, at + 4, rect.y0) ||
        !ReadI32(data, size, at + 8, rect.x1) || !ReadI32(data, size, at + 12, rect.y1)) {
      return Result<MissionMap>::Fail("map roof rectangle could not be read");
    }
    if (rect.x0 == 0 && rect.y0 == 0 && rect.x1 == 0 && rect.y1 == 0) {
      break;
    }
    map.roofs.push_back(rect);
  }

  const size_t rooms_at = roofs_at + 0x400;
  for (int i = 0; i < kMapRooms; ++i) {
    const size_t at = rooms_at + static_cast<size_t>(i) * 16;
    int32_t left = 0;
    if (!ReadI32(data, size, at, left)) {
      return Result<MissionMap>::Fail("map room rectangle could not be read");
    }
    if (left <= 0) {
      break;
    }
    RoomRect room;
    room.box.x0 = left;
    if (!ReadI32(data, size, at + 4, room.box.y0) || !ReadI32(data, size, at + 8, room.box.x1) ||
        !ReadI32(data, size, at + 12, room.box.y1)) {
      return Result<MissionMap>::Fail("map room rectangle could not be read");
    }
    room.kind = data[rooms_at + 0x3c0 + static_cast<size_t>(i)];
    map.rooms.push_back(room);
  }

  const size_t units_at = rooms_at + 0x400;
  map.units.resize(kMapUnits);
  for (int i = 0; i < kMapUnits; ++i) {
    const size_t at = units_at + static_cast<size_t>(i) * kMapUnitBytes;
    MapUnit& unit = map.units[static_cast<size_t>(i)];
    if (!ReadU16(data, size, at, unit.id) || !ReadU16(data, size, at + 0x02, unit.x) ||
        !ReadU16(data, size, at + 0x04, unit.y)) {
      return Result<MissionMap>::Fail("map unit " + std::to_string(i) + " position could not be read");
    }
    unit.order = data[at + 0x21];
    unit.state = data[at + 0x22];
    unit.owner = data[at + 0x24];
    unit.behavior = data[at + 0x26];
    unit.ammo = data[at + 0x2c];
    unit.running = data[at + 0x2d];
    if (!ReadU16(data, size, at + 0x30, unit.cash) || !ReadU16(data, size, at + 0x32, unit.cash_cap)) {
      return Result<MissionMap>::Fail("map unit " + std::to_string(i) + " cash could not be read");
    }
    unit.atk_bonus = data[at + 0x34];
    unit.def_bonus = data[at + 0x35];
    uint16_t hp_raw = 0;
    uint16_t max_hp_raw = 0;
    if (!ReadU16(data, size, at + 0x36, hp_raw) || !ReadU16(data, size, at + 0x38, max_hp_raw)) {
      return Result<MissionMap>::Fail("map unit " + std::to_string(i) + " hit points could not be read");
    }
    unit.hp = static_cast<int16_t>(hp_raw);
    unit.max_hp = static_cast<int16_t>(max_hp_raw);
    unit.wp_dir = data[at + 0x41] == 0 ? 1 : data[at + 0x41];
    for (int w = 0; w < 10; ++w) {
      if (!ReadU32(data, size, at + 0x44 + static_cast<size_t>(w) * 4, unit.waypoints[w]) ||
          !ReadU16(data, size, at + 0x6c + static_cast<size_t>(w) * 2, unit.waits[w])) {
        return Result<MissionMap>::Fail("map unit " + std::to_string(i) + " route could not be read");
      }
    }
    unit.wp_count = data[at + 0x80];
    unit.wp_mode = data[at + 0x81];
    unit.type = data[at + 0x8c];
    unit.facing = data[at + 0x8d];
    unit.overlay = data[at + 0x8e];
    unit.frame = data[at + 0x8f];
    unit.overlay_gate = data[at + 0x91];
    unit.selected = data[at + 0x92];
    unit.effect_frame = data[at + 0x93];
    unit.effect_kind = data[at + 0xa0];
    unit.used = unit.state < 0xFE;
  }

  const size_t name_at = units_at + kUnitBytes;
  map.tileset = CStringField(data + name_at, 12);

  size_t at = kBeforeStrings;
  if (!Need(data, size, at, 1, "map title", error)) {
    return Result<MissionMap>::Fail(error);
  }
  const uint8_t title_len = data[at];
  at += 1;
  if (!Need(data, size, at, title_len, "map title", error)) {
    return Result<MissionMap>::Fail(error);
  }
  map.title.assign(reinterpret_cast<const char*>(data + at), title_len);
  at += title_len;
  if (!Need(data, size, at, 2, "map briefing", error)) {
    return Result<MissionMap>::Fail(error);
  }
  uint16_t brief_len = 0;
  if (!ReadU16(data, size, at, brief_len)) {
    return Result<MissionMap>::Fail("map briefing length could not be read");
  }
  at += 2;
  if (!Need(data, size, at, brief_len, "map briefing", error)) {
    return Result<MissionMap>::Fail(error);
  }
  map.briefing.assign(reinterpret_cast<const char*>(data + at), brief_len);
  at += brief_len;
  if (!Need(data, size, at, kMapSettingsBytes, "map settings", error)) {
    return Result<MissionMap>::Fail(error);
  }
  std::memcpy(map.settings.data(), data + at, kMapSettingsBytes);
  map.night = map.settings[0x20] != 0;
  at += kMapSettingsBytes;
  map.trailing = size - at;
  return Result<MissionMap>::Success(std::move(map));
}

Result<LightMap> ParseLmp(const uint8_t* data, size_t size) {
  if (data == nullptr || size != static_cast<size_t>(kLightBytes)) {
    return Result<LightMap>::Fail("lmp is " + std::to_string(data == nullptr ? 0 : size) +
                                 " bytes, expected 40000");
  }
  LightMap light;
  light.level.assign(data, data + size);
  return Result<LightMap>::Success(std::move(light));
}

Result<GameLt> ParseGamelt(const uint8_t* data, size_t size) {
  if (data == nullptr || size != static_cast<size_t>(kGameltBytes)) {
    return Result<GameLt>::Fail("gamelt.lut is " + std::to_string(data == nullptr ? 0 : size) +
                               " bytes, expected 4096");
  }
  GameLt lut;
  std::memcpy(lut.bytes.data(), data, kGameltBytes);
  return Result<GameLt>::Success(std::move(lut));
}

Result<GameTr> ParseGametr(const uint8_t* data, size_t size) {
  if (data == nullptr || size != static_cast<size_t>(kGametrBytes)) {
    return Result<GameTr>::Fail("gametr.lut is " + std::to_string(data == nullptr ? 0 : size) +
                               " bytes, expected 65536");
  }
  GameTr lut;
  std::memcpy(lut.bytes.data(), data, kGametrBytes);
  return Result<GameTr>::Success(std::move(lut));
}

} // namespace bd
