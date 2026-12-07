#pragma once

#include "engine/container.hpp"
#include "engine/palette.hpp"
#include "engine/rle.hpp"
#include "engine/result.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// alforno.23 bank index (docs/formats/sprite-container.md section 3):
// record k = slot*128 + direction*16 + frame*2 + layer
// slot 0..5, direction 0..7, frame 0..7, layer 0 sprite / 1 outline.

inline constexpr int kBankSlots = 6;
inline constexpr int kBankDirs = 8;
inline constexpr int kBankFrames = 8;
inline constexpr int kBankLayers = 2;
inline constexpr int kBankRecordCount = kBankSlots * kBankDirs * kBankFrames * kBankLayers;

inline int BankRecordIndex(int slot, int dir, int frame, int layer) {
  return ((slot * kBankDirs + dir) * kBankFrames + frame) * kBankLayers + layer;
}

struct CspFile {
  uint16_t records_per_group = 0;
  std::vector<Frame> frames;
};

struct BankContainer {
  std::vector<std::vector<FrameRecord>> banks;
};

struct ArchiveEntry {
  enum class Kind { Empty, Bmp, Wav, Other };
  Kind kind = Kind::Empty;
  IndexedImage image;
  std::string error;
};

struct ArchiveFile {
  std::vector<ArchiveEntry> entries;
};

Result<CspFile> ParseCsp(const uint8_t* data, size_t size);
Result<std::vector<FrameRecord>> ParseBank(const uint8_t* data, size_t size);
Result<BankContainer> ParseBankContainer(const uint8_t* data, size_t size);
Result<ArchiveFile> ParseArchive(const uint8_t* data, size_t size);
Result<Frame> DecodeBankRecord(const FrameRecord& record);

} // namespace bd
