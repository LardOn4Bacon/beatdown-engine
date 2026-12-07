#include "engine/container.hpp"

#include "engine/binary.hpp"

#include <string>

namespace bd {

Result<Container> ParseContainer(const uint8_t* data, size_t size) {
  if (data == nullptr || size < 8) {
    return Result<Container>::Fail("container is shorter than the header fields");
  }
  uint32_t header_size = 0;
  uint32_t count = 0;
  if (!ReadU32(data, size, 0, header_size) || !ReadU32(data, size, 4, count)) {
    return Result<Container>::Fail("container is shorter than the header fields");
  }
  if (header_size != kContainerHeaderSize) {
    return Result<Container>::Fail("container header size is " + std::to_string(header_size) + ", expected 1032");
  }
  if (count > kContainerMaxEntries) {
    return Result<Container>::Fail("container entry count " + std::to_string(count) + " exceeds 128");
  }
  if (size < kContainerHeaderSize) {
    return Result<Container>::Fail("container is shorter than the 1032-byte header");
  }

  uint32_t sizes[kContainerMaxEntries];
  uint32_t offsets[kContainerMaxEntries];
  for (uint32_t i = 0; i < kContainerMaxEntries; ++i) {
    if (!ReadU32(data, size, 8 + static_cast<size_t>(i) * 4, sizes[i]) ||
        !ReadU32(data, size, 0x208 + static_cast<size_t>(i) * 4, offsets[i])) {
      return Result<Container>::Fail("container header could not be read");
    }
  }
  for (uint32_t i = count; i < kContainerMaxEntries; ++i) {
    if (sizes[i] != 0 || offsets[i] != 0) {
      return Result<Container>::Fail("container unused slot " + std::to_string(i) + " is not zero");
    }
  }

  Container container;
  container.count = count;
  container.entries.resize(count);
  uint64_t cursor = kContainerHeaderSize;
  for (uint32_t i = 0; i < count; ++i) {
    if (static_cast<uint64_t>(offsets[i]) != cursor) {
      return Result<Container>::Fail("container entry " + std::to_string(i) + " offset is " +
                                      std::to_string(offsets[i]) + ", expected " + std::to_string(cursor));
    }
    const uint64_t end = cursor + sizes[i];
    if (end < cursor || end > size) {
      return Result<Container>::Fail("container entry " + std::to_string(i) + " extends outside the file");
    }
    container.entries[i].offset = offsets[i];
    container.entries[i].size = sizes[i];
    cursor = end;
  }
  if (cursor != size) {
    return Result<Container>::Fail("container entry sizes sum to " + std::to_string(cursor - kContainerHeaderSize) +
                                    ", expected " + std::to_string(size - kContainerHeaderSize));
  }
  return Result<Container>::Success(std::move(container));
}

Result<ByteSpan> ContainerEntryBytes(const Container& container, const uint8_t* data, size_t size, uint32_t index) {
  if (data == nullptr) {
    return Result<ByteSpan>::Fail("container has no bytes");
  }
  if (index >= container.count || index >= container.entries.size()) {
    return Result<ByteSpan>::Fail("container entry " + std::to_string(index) + " is out of range");
  }
  const ContainerEntry& entry = container.entries[index];
  const uint64_t end = static_cast<uint64_t>(entry.offset) + entry.size;
  if (end < entry.offset || end > size) {
    return Result<ByteSpan>::Fail("container entry " + std::to_string(index) + " extends outside the file");
  }
  ByteSpan span;
  span.data = data + entry.offset;
  span.size = entry.size;
  return Result<ByteSpan>::Success(span);
}

} // namespace bd
