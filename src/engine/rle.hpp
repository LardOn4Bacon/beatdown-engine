#pragma once

#include "engine/result.hpp"

#include <cstdint>
#include <vector>

namespace bd {

// RLE frame record (docs/formats/sprite-container.md section 2).
// Transparent pixels are skips, not a palette index. -1 marks a skip.
// There is no hotspot field in the record.

struct Frame {
  int width = 0;
  int height = 0;
  bool empty = false;
  std::vector<int16_t> pixels;
};

struct FrameRecord {
  bool empty = false;
  std::vector<uint8_t> body;
};

Result<std::vector<FrameRecord>> SplitFrameRecords(const uint8_t* data, size_t size);

// `height` is the caller-supplied H (greater than 1). Rows that disagree in width fail.
Result<Frame> DecodeRleFrame(const uint8_t* body, size_t size, int height);
Result<Frame> DecodeRleFrame(const uint8_t* body, size_t size, int height, int width);

// Smallest H > 1 whose rows share one width. Heights at or above 400 are not searched.
// Shipped sprite files do not use this: their sizes are fixed (sprites.hpp).
Result<Frame> DecodeRleFrame(const uint8_t* body, size_t size);

} // namespace bd
