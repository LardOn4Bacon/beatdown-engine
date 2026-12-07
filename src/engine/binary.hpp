#pragma once

#include <cstddef>
#include <cstdint>

namespace bd {

// Little-endian reads. A short buffer is a failed read, never a wrapped offset.

inline bool ReadU8(const uint8_t* data, size_t size, size_t offset, uint8_t& out) {
  if (data == nullptr || offset >= size) {
    return false;
  }
  out = data[offset];
  return true;
}

inline bool ReadU16(const uint8_t* data, size_t size, size_t offset, uint16_t& out) {
  if (data == nullptr || offset > size || size - offset < 2) {
    return false;
  }
  out = static_cast<uint16_t>(data[offset] | (static_cast<uint16_t>(data[offset + 1]) << 8));
  return true;
}

inline bool ReadI16(const uint8_t* data, size_t size, size_t offset, int16_t& out) {
  uint16_t raw = 0;
  if (!ReadU16(data, size, offset, raw)) {
    return false;
  }
  out = static_cast<int16_t>(raw);
  return true;
}

inline bool ReadU32(const uint8_t* data, size_t size, size_t offset, uint32_t& out) {
  if (data == nullptr || offset > size || size - offset < 4) {
    return false;
  }
  out = static_cast<uint32_t>(data[offset]) | (static_cast<uint32_t>(data[offset + 1]) << 8) |
        (static_cast<uint32_t>(data[offset + 2]) << 16) | (static_cast<uint32_t>(data[offset + 3]) << 24);
  return true;
}

inline bool ReadI32(const uint8_t* data, size_t size, size_t offset, int32_t& out) {
  uint32_t raw = 0;
  if (!ReadU32(data, size, offset, raw)) {
    return false;
  }
  out = static_cast<int32_t>(raw);
  return true;
}

} // namespace bd
