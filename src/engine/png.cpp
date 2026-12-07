#include "engine/png.hpp"

#include <algorithm>
#include <fstream>
#include <vector>

namespace bd {
namespace {

uint32_t Crc32(const uint8_t* data, size_t size) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      const uint32_t mask = -(crc & 1u);
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

uint32_t Adler32(const uint8_t* data, size_t size) {
  uint32_t a = 1;
  uint32_t b = 0;
  for (size_t i = 0; i < size; ++i) {
    a += data[i];
    b += a;
    a %= 65521u;
    b %= 65521u;
  }
  return (b << 16) | a;
}

void PutBE32(std::vector<uint8_t>& out, uint32_t value) {
  out.push_back(static_cast<uint8_t>((value >> 24) & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 16) & 0xff));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
  out.push_back(static_cast<uint8_t>(value & 0xff));
}

void WriteChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t size) {
  PutBE32(out, static_cast<uint32_t>(size));
  const size_t type_at = out.size();
  out.insert(out.end(), type, type + 4);
  if (size > 0) {
    out.insert(out.end(), data, data + size);
  }
  const uint32_t crc = Crc32(out.data() + type_at, 4 + size);
  PutBE32(out, crc);
}

std::vector<uint8_t> ZlibStore(const uint8_t* data, size_t size) {
  std::vector<uint8_t> out;
  out.push_back(0x78);
  out.push_back(0x01);
  size_t offset = 0;
  if (size == 0) {
    out.push_back(0x01);
    out.push_back(0x00);
    out.push_back(0x00);
    out.push_back(0xff);
    out.push_back(0xff);
  }
  while (offset < size) {
    const size_t chunk = std::min<size_t>(65535, size - offset);
    const bool last = offset + chunk >= size;
    out.push_back(last ? 0x01 : 0x00);
    const uint16_t len = static_cast<uint16_t>(chunk);
    const uint16_t nlen = static_cast<uint16_t>(~len);
    out.push_back(static_cast<uint8_t>(len & 0xff));
    out.push_back(static_cast<uint8_t>((len >> 8) & 0xff));
    out.push_back(static_cast<uint8_t>(nlen & 0xff));
    out.push_back(static_cast<uint8_t>((nlen >> 8) & 0xff));
    out.insert(out.end(), data + offset, data + offset + chunk);
    offset += chunk;
  }
  const uint32_t adler = Adler32(data, size);
  PutBE32(out, adler);
  return out;
}

} // namespace

bool WritePng(const std::string& path, int width, int height, const uint8_t* rgba) {
  if (width <= 0 || height <= 0 || rgba == nullptr) {
    return false;
  }
  const size_t stride = static_cast<size_t>(width) * 4;
  std::vector<uint8_t> raw(static_cast<size_t>(height) * (stride + 1));
  for (int y = 0; y < height; ++y) {
    uint8_t* dst = raw.data() + static_cast<size_t>(y) * (stride + 1);
    dst[0] = 0;
    const uint8_t* src = rgba + static_cast<size_t>(y) * stride;
    std::copy(src, src + stride, dst + 1);
  }
  const std::vector<uint8_t> zlib = ZlibStore(raw.data(), raw.size());

  std::vector<uint8_t> png;
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  png.insert(png.end(), sig, sig + 8);

  uint8_t ihdr[13];
  ihdr[0] = static_cast<uint8_t>((static_cast<uint32_t>(width) >> 24) & 0xff);
  ihdr[1] = static_cast<uint8_t>((static_cast<uint32_t>(width) >> 16) & 0xff);
  ihdr[2] = static_cast<uint8_t>((static_cast<uint32_t>(width) >> 8) & 0xff);
  ihdr[3] = static_cast<uint8_t>(static_cast<uint32_t>(width) & 0xff);
  ihdr[4] = static_cast<uint8_t>((static_cast<uint32_t>(height) >> 24) & 0xff);
  ihdr[5] = static_cast<uint8_t>((static_cast<uint32_t>(height) >> 16) & 0xff);
  ihdr[6] = static_cast<uint8_t>((static_cast<uint32_t>(height) >> 8) & 0xff);
  ihdr[7] = static_cast<uint8_t>(static_cast<uint32_t>(height) & 0xff);
  ihdr[8] = 8;
  ihdr[9] = 6;
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;
  WriteChunk(png, "IHDR", ihdr, sizeof ihdr);
  WriteChunk(png, "IDAT", zlib.data(), zlib.size());
  WriteChunk(png, "IEND", nullptr, 0);

  std::ofstream out(path, std::ios::binary);
  if (!out) {
    return false;
  }
  out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
  return static_cast<bool>(out);
}

} // namespace bd
