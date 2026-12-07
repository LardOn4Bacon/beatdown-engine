#pragma once

#include "engine/color.hpp"
#include "engine/result.hpp"

#include <cstdint>
#include <vector>

namespace bd {

// BMP colour table (docs/formats/palette.md). Channel order in the file is B, G, R.
// biClrUsed == 0 means 256 entries. Values are 8-bit, not VGA 6-bit.

struct Palette {
  std::vector<Color> colors;

  bool operator==(const Palette& other) const { return colors == other.colors; }
};

struct IndexedImage {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> indices;
  Palette palette;
};

Result<Palette> ParseBmpPalette(const uint8_t* data, size_t size);
Result<IndexedImage> ParseBmpImage(const uint8_t* data, size_t size);

} // namespace bd
