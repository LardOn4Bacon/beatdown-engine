#pragma once

#include "engine/result.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Resource container (docs/formats/sprite-container.md section 1).
// BEATDOWN.DAT and res/alforno.23. Little endian, fixed 1032-byte header.

inline constexpr uint32_t kContainerHeaderSize = 0x408;
inline constexpr uint32_t kContainerMaxEntries = 128;

struct ContainerEntry {
  uint32_t offset = 0;
  uint32_t size = 0;
};

struct Container {
  uint32_t count = 0;
  std::vector<ContainerEntry> entries;
};

struct ByteSpan {
  const uint8_t* data = nullptr;
  size_t size = 0;
};

Result<Container> ParseContainer(const uint8_t* data, size_t size);
Result<ByteSpan> ContainerEntryBytes(const Container& container, const uint8_t* data, size_t size, uint32_t index);

} // namespace bd
