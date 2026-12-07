#pragma once

#include "engine/result.hpp"

#include <cstdint>
#include <vector>

namespace bd {

// City tileset .cti (docs/formats/cti.md). 1024 definitions, then image set A, then set B.

inline constexpr int kTileDefs = 1024;
inline constexpr int kTileDefBytes = 56;
inline constexpr int kTileLayers = 5;
inline constexpr int kMaxTileImages = 600;

struct TileLayer {
  uint16_t image = 0;
  int16_t yoff = 0;
  int16_t xoff = 0;
  uint8_t width = 0;
  uint8_t height = 0;
  uint8_t pass = 0;
  uint8_t light = 0;
};

struct TileDef {
  uint8_t layer_count = 0;
  uint8_t scratch = 0;
  // decoder answer 2026-12-07, spec PR pending: byte +2 is the tile's z (96 on flat ground).
  uint8_t z = 0;
  uint8_t pad = 0;
  uint16_t flags = 0;
  TileLayer layers[kTileLayers]{};
};

struct TileImage {
  std::vector<uint8_t> body;
};

struct Tileset {
  std::vector<TileDef> defs;
  std::vector<TileImage> images_a;
  std::vector<TileImage> images_b;
};

Result<Tileset> ParseCti(const uint8_t* data, size_t size);

} // namespace bd
