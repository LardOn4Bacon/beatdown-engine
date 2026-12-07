#include "engine/palette.hpp"

#include "engine/binary.hpp"

#include <string>

namespace bd {
namespace {

Result<Palette> ReadPalette(const uint8_t* data, size_t size, uint32_t bi_size, uint32_t count) {
  if (count == 0 || count > 256) {
    return Result<Palette>::Fail("BMP palette has " + std::to_string(count) + " entries");
  }
  if (bi_size > static_cast<uint32_t>(size) || 14u > static_cast<uint32_t>(size) - bi_size) {
    return Result<Palette>::Fail("BMP colour table starts outside the file");
  }
  const uint64_t origin = 14ull + bi_size;
  const uint64_t bytes = static_cast<uint64_t>(count) * 4ull;
  if (origin > size || bytes > size - origin) {
    return Result<Palette>::Fail("BMP colour table extends outside the file");
  }
  Palette palette;
  palette.colors.resize(count);
  const size_t base = static_cast<size_t>(origin);
  for (uint32_t i = 0; i < count; ++i) {
    const size_t at = base + static_cast<size_t>(i) * 4;
    palette.colors[i] = Color{data[at + 2], data[at + 1], data[at], 255};
  }
  return Result<Palette>::Success(std::move(palette));
}

} // namespace

Result<Palette> ParseBmpPalette(const uint8_t* data, size_t size) {
  if (data == nullptr || size < 54) {
    return Result<Palette>::Fail("BMP is shorter than a 40-byte info header");
  }
  if (data[0] != 'B' || data[1] != 'M') {
    return Result<Palette>::Fail("BMP signature is missing");
  }
  uint32_t bi_size = 0;
  if (!ReadU32(data, size, 14, bi_size)) {
    return Result<Palette>::Fail("BMP info header could not be read");
  }
  if (bi_size < 40) {
    return Result<Palette>::Fail("BMP info header is " + std::to_string(bi_size) + " bytes, expected at least 40");
  }
  uint16_t bpp = 0;
  if (!ReadU16(data, size, 28, bpp)) {
    return Result<Palette>::Fail("BMP bit depth could not be read");
  }
  if (bpp != 8) {
    return Result<Palette>::Fail("BMP bit depth is " + std::to_string(bpp) + ", expected 8");
  }
  uint32_t used = 0;
  if (!ReadU32(data, size, 46, used)) {
    return Result<Palette>::Fail("BMP biClrUsed could not be read");
  }
  if (used > 256) {
    return Result<Palette>::Fail("BMP biClrUsed is " + std::to_string(used) + ", expected 0..256");
  }
  const uint32_t count = used == 0 ? 256u : used;
  return ReadPalette(data, size, bi_size, count);
}

Result<IndexedImage> ParseBmpImage(const uint8_t* data, size_t size) {
  auto palette = ParseBmpPalette(data, size);
  if (!palette) {
    return Result<IndexedImage>::Fail(palette.error);
  }
  uint32_t compression = 0;
  if (!ReadU32(data, size, 30, compression)) {
    return Result<IndexedImage>::Fail("BMP compression could not be read");
  }
  if (compression != 0) {
    return Result<IndexedImage>::Fail("BMP is compressed; only uncompressed images are specified");
  }
  int32_t width = 0;
  int32_t height = 0;
  if (!ReadI32(data, size, 18, width) || !ReadI32(data, size, 22, height)) {
    return Result<IndexedImage>::Fail("BMP dimensions could not be read");
  }
  if (width <= 0) {
    return Result<IndexedImage>::Fail("BMP width is " + std::to_string(width));
  }
  if (height <= 0) {
    return Result<IndexedImage>::Fail("BMP height is " + std::to_string(height) + "; bottom-up images have a positive height");
  }
  uint32_t bi_size = 0;
  ReadU32(data, size, 14, bi_size);
  // decoder answer 2026-12-07, spec PR pending: pixels start right after the colour
  // table. Game BMPs use a 1024-byte table (biClrUsed 0). bfOffBits is ignored.
  // Bytes after the pixel array are ignored.
  const uint64_t pixel_at = 14ull + bi_size + static_cast<uint64_t>(palette.value.colors.size()) * 4ull;
  if (pixel_at > size) {
    return Result<IndexedImage>::Fail("BMP pixels start outside the file");
  }
  const uint64_t stride = (static_cast<uint64_t>(width) + 3ull) & ~3ull;
  const uint64_t rows = static_cast<uint64_t>(height);
  if (stride == 0 || rows > (size - static_cast<size_t>(pixel_at)) / stride) {
    return Result<IndexedImage>::Fail("BMP pixels extend outside the file");
  }
  const uint64_t count64 = static_cast<uint64_t>(width) * rows;
  if (count64 > size) {
    return Result<IndexedImage>::Fail("BMP dimensions do not fit in the file");
  }

  IndexedImage image;
  image.width = width;
  image.height = height;
  image.palette = std::move(palette.value);
  image.indices.assign(static_cast<size_t>(count64), 0);
  const uint8_t* pixels = data + static_cast<size_t>(pixel_at);
  for (int src_y = 0; src_y < height; ++src_y) {
    const int dst_y = height - 1 - src_y;
    const uint8_t* row = pixels + static_cast<size_t>(src_y) * static_cast<size_t>(stride);
    uint8_t* dst = image.indices.data() + static_cast<size_t>(dst_y) * static_cast<size_t>(width);
    for (int x = 0; x < width; ++x) {
      dst[x] = row[x];
    }
  }
  return Result<IndexedImage>::Success(std::move(image));
}

} // namespace bd
