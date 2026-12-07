#include "engine/cti.hpp"

#include "engine/binary.hpp"

#include <string>

namespace bd {
namespace {

Result<std::vector<TileImage>> ReadImageSet(const uint8_t* data, size_t size, size_t& at, int count,
                                            const char* name) {
  std::vector<TileImage> images;
  images.reserve(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) {
    if (at > size || size - at < 2) {
      return Result<std::vector<TileImage>>::Fail(std::string(name) + " image " + std::to_string(i) +
                                                   " length extends outside the file");
    }
    uint16_t len = 0;
    if (!ReadU16(data, size, at, len)) {
      return Result<std::vector<TileImage>>::Fail(std::string(name) + " image length could not be read");
    }
    at += 2;
    if (static_cast<size_t>(len) > size - at) {
      return Result<std::vector<TileImage>>::Fail(std::string(name) + " image " + std::to_string(i) +
                                                   " extends outside the file");
    }
    TileImage image;
    if (len > 0) {
      image.body.assign(data + at, data + at + len);
    }
    images.push_back(std::move(image));
    at += len;
  }
  return Result<std::vector<TileImage>>::Success(std::move(images));
}

} // namespace

Result<Tileset> ParseCti(const uint8_t* data, size_t size) {
  constexpr size_t kDefsBytes = static_cast<size_t>(kTileDefs) * kTileDefBytes;
  if (data == nullptr || size < kDefsBytes + 2) {
    return Result<Tileset>::Fail("cti is shorter than the tile definitions and image count");
  }
  uint16_t count = 0;
  if (!ReadU16(data, size, kDefsBytes, count)) {
    return Result<Tileset>::Fail("cti image count could not be read");
  }
  if (count > kMaxTileImages) {
    return Result<Tileset>::Fail("cti image count " + std::to_string(count) + " is above 600");
  }

  Tileset tiles;
  tiles.defs.resize(kTileDefs);
  for (int i = 0; i < kTileDefs; ++i) {
    const size_t base = static_cast<size_t>(i) * kTileDefBytes;
    TileDef& def = tiles.defs[static_cast<size_t>(i)];
    def.layer_count = data[base];
    def.scratch = data[base + 1];
    def.z = data[base + 2];
    def.pad = data[base + 3];
    if (!ReadU16(data, size, base + 4, def.flags)) {
      return Result<Tileset>::Fail("cti def " + std::to_string(i) + " flags could not be read");
    }
    if (def.layer_count > kTileLayers) {
      return Result<Tileset>::Fail("cti def " + std::to_string(i) + " has " + std::to_string(def.layer_count) +
                                   " layers, the maximum is 5");
    }
    int previous_pass = -1;
    for (int layer = 0; layer < def.layer_count; ++layer) {
      const size_t at = base + 6 + static_cast<size_t>(layer) * 10;
      TileLayer& out = def.layers[layer];
      if (!ReadU16(data, size, at, out.image) || !ReadI16(data, size, at + 2, out.yoff) ||
          !ReadI16(data, size, at + 4, out.xoff)) {
        return Result<Tileset>::Fail("cti def " + std::to_string(i) + " layer " + std::to_string(layer) +
                                     " could not be read");
      }
      out.width = data[at + 6];
      out.height = data[at + 7];
      out.pass = data[at + 8];
      out.light = data[at + 9];
      if (out.image >= count) {
        return Result<Tileset>::Fail("cti def " + std::to_string(i) + " layer " + std::to_string(layer) +
                                     " image " + std::to_string(out.image) + " is outside the image set");
      }
      if (out.pass > 5) {
        return Result<Tileset>::Fail("cti def " + std::to_string(i) + " layer " + std::to_string(layer) +
                                     " pass " + std::to_string(out.pass) + " is outside 0..5");
      }
      if (out.light > 3) {
        return Result<Tileset>::Fail("cti def " + std::to_string(i) + " layer " + std::to_string(layer) +
                                     " light mode " + std::to_string(out.light) + " is outside 0..3");
      }
      if (out.pass < previous_pass) {
        return Result<Tileset>::Fail("cti def " + std::to_string(i) + " layers are not in ascending pass order");
      }
      previous_pass = out.pass;
    }
  }

  size_t at = kDefsBytes + 2;
  auto set_a = ReadImageSet(data, size, at, count, "cti set A");
  if (!set_a) {
    return Result<Tileset>::Fail(set_a.error);
  }
  auto set_b = ReadImageSet(data, size, at, count, "cti set B");
  if (!set_b) {
    return Result<Tileset>::Fail(set_b.error);
  }
  if (at != size) {
    return Result<Tileset>::Fail("cti has " + std::to_string(size - at) + " trailing bytes");
  }
  tiles.images_a = std::move(set_a.value);
  tiles.images_b = std::move(set_b.value);
  return Result<Tileset>::Success(std::move(tiles));
}

} // namespace bd
