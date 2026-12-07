#pragma once

#include "engine/container.hpp"
#include "engine/palette.hpp"
#include "engine/rle.hpp"
#include "engine/result.hpp"

#include <cstdint>
#include <string>
#include <string_view>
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

// decoder answer 2026-12-07, spec PR pending. Shipped frame sizes are fixed.
// alforno.23, blood.csp and bloodspt.csp are 84x90. molotov.csp is 32x35.
inline constexpr int kAlfornoWidth = 84;
inline constexpr int kAlfornoHeight = 90;
inline constexpr int kMolotovWidth = 32;
inline constexpr int kMolotovHeight = 35;

// decoder answer 2026-12-07, spec PR pending. .csp records are read to EOF.
// The shipped files use a group size of 8. A stored 0 is read as 1.
inline constexpr int kEffectGroupSize = 8;

// record k = slot*128 + direction*16 + frame*2 + layer
// decoder answer 2026-12-07, spec PR pending:
//   direction runs clockwise on screen, 0 down-right ... 7 right
//   slot 0 idle, 1 walk, 2 attack, 3 run, 4 death, 5 always empty
inline int BankRecordIndex(int slot, int dir, int frame, int layer) {
  return ((slot * kBankDirs + dir) * kBankFrames + frame) * kBankLayers + layer;
}

inline const char* FacingName(int dir) {
  static const char* kNames[kBankDirs] = {"DOWN-RIGHT", "DOWN", "DOWN-LEFT", "LEFT",
                                           "UP-LEFT",    "UP",   "UP-RIGHT",  "RIGHT"};
  if (dir < 0 || dir >= kBankDirs) {
    return "DIR";
  }
  return kNames[dir];
}

inline const char* ActionName(int slot) {
  static const char* kNames[kBankSlots] = {"IDLE", "WALK", "ATTACK", "RUN", "DEATH", "EMPTY"};
  if (slot < 0 || slot >= kBankSlots) {
    return "SLOT";
  }
  return kNames[slot];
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

// decoder answer 2026-12-07, spec PR pending: shipped frame sizes are fixed.
// alforno.23, blood.csp, and bloodspt.csp are 84x90. molotov.csp is 32x35.
// Other names are not fixed by that answer; width 0 means the caller has no fixed size.
struct FrameSize {
  int width = 0;
  int height = 0;
};

FrameSize FixedSpriteSize(std::string_view filename);

// width and height 0 keep the height search for files whose size is not fixed.
// A positive size decodes every non-empty frame at that size. Records are read to EOF.
Result<CspFile> ParseCsp(const uint8_t* data, size_t size, int width = 0, int height = 0);
Result<std::vector<FrameRecord>> ParseBank(const uint8_t* data, size_t size);
Result<BankContainer> ParseBankContainer(const uint8_t* data, size_t size);
Result<ArchiveFile> ParseArchive(const uint8_t* data, size_t size);
Result<Frame> DecodeBankRecord(const FrameRecord& record, int width = 0, int height = 0);

} // namespace bd
