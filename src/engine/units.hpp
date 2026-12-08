#pragma once

#include "engine/cti.hpp"
#include "engine/mapfile.hpp"
#include "engine/palette.hpp"
#include "engine/result.hpp"
#include "engine/sprites.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Unit sprites, placement and timing.
// docs/formats/map-objects.md, docs/formats/sprite-container.md,
// docs/formats/map.md, plus decoder answers dated 2026-12-07 (spec PR pending).
// Anything still missing is a named constant marked provisional or not decoded yet.

inline constexpr int kUnitSubcell = 33;

// Sprite top-left. Confirmed by the exe draw at 0x41f640.
// decoder answer 2026-12-07.
// qx is the left edge of the cell's 64x48 ground diamond.
// qy is the diamond's top minus the tile z (byte +2; 96 on flat ground).
//   left = qx + (fx - fy) * 32 / 33 - kUnitPlaceDx
//   top  = qy + (fx + fy) * 24 / 33 + kUnitPlaceDy
// fx = x % 33, fy = y % 33.
inline constexpr int kUnitPlaceDx = 9;
inline constexpr int kUnitPlaceDy = 39;

// Sprite-local foot. It places the selection box and the health bar only.
// It is not the map anchor. decoder answer 2026-12-07.
inline constexpr int kUnitFootX = 42;
inline constexpr int kUnitFootY = 70;

// Selection box inside the frame. The range is read as inclusive.
// provisional, decoder guess.
inline constexpr int kSelectX0 = 24;
inline constexpr int kSelectY0 = 10;
inline constexpr int kSelectX1 = 60;
inline constexpr int kSelectY1 = 71;

// Health bar origin inside the frame. The spec names the point, not the size.
// One pixel tall, on that row, so it does not cover the foot at about y 70.
// The width is not in the spec. provisional, decoder guess.
inline constexpr int kHealthBarX = 22;
inline constexpr int kHealthBarY = 68;
inline constexpr int kHealthBarW = 38;
inline constexpr int kHealthBarH = 1;

// Molotov is 32x35 and is drawn centered at (x - 16, y - 17), where (x, y) is
// the unit top-left shared with blood, bloodspt and the outline.
// provisional, decoder guess: the center point is that top-left.
inline constexpr int kMolotovShiftX = 16;
inline constexpr int kMolotovShiftY = 17;

// Attack frames 1, 3 and 5 carry the muzzle flash in the sprite itself.
// decoder answer 2026-12-07, spec PR pending. No separate flash record is named.
inline constexpr int kAttackMuzzleFrames[] = {1, 3, 5};

inline bool AttackMuzzle(int frame) {
  for (int value : kAttackMuzzleFrames) {
    if (value == frame) {
      return true;
    }
  }
  return false;
}

// Unit-type table. docs/formats/map-objects.md rules data, plus
// decoder answer 2026-12-07. 18 rows of 13 u16. The bytes are data, not code.
//
// VA 0x433d50. Image base 0x400000.
// file offset = VA - image base - section RVA + raw pointer.
// .data has RVA 0x32000 and raw 0x30800, so a .data VA maps by subtracting 0x401800.
// .text maps by subtracting 0x400C00. .rdata maps by subtracting 0x400E00.
inline constexpr uint32_t kExeImageBase = 0x400000;
inline constexpr uint32_t kUnitTimingVa = 0x433d50;
inline constexpr uint32_t kExeDataRva = 0x32000;
inline constexpr uint32_t kExeDataRaw = 0x30800;
inline constexpr uint32_t kExeDataVaToFile = kExeImageBase + (kExeDataRva - kExeDataRaw);
inline constexpr uint32_t kExeTextVaToFile = 0x400C00;
inline constexpr uint32_t kExeRdataVaToFile = 0x400E00;
inline constexpr uint32_t kUnitTimingFileOffset = kUnitTimingVa - kExeDataVaToFile;
inline constexpr int kUnitTimingRows = 18;
inline constexpr int kUnitTimingWords = 13;
inline constexpr int kUnitTimingBytes = kUnitTimingRows * kUnitTimingWords * 2;

static_assert(kExeDataVaToFile == 0x401800);
static_assert(kUnitTimingFileOffset == 0x32550);
static_assert(kUnitTimingBytes == 468);

// Row 0 must start with these words. Anything else is the wrong exe or version.
// decoder answer 2026-12-07.
inline constexpr uint16_t kUnitTimingSignature[] = {60, 63, 62, 80, 290, 220, 20000};
inline constexpr int kUnitTimingSignatureWords = 7;

// docs/rules/units.md section 2. Word 0 is think_ms, word 6 is idle_pause_ms.
// Words 4 and 5 are walk and run ms per cell.
inline constexpr int kTimingWordThink = 0;
inline constexpr int kTimingWordWalkFrame = 1;
inline constexpr int kTimingWordRunFrame = 2;
inline constexpr int kTimingWordIdleFrame = 3;
inline constexpr int kTimingWordWalkStep = 4;
inline constexpr int kTimingWordRunStep = 5;
inline constexpr int kTimingWordIdlePause = 6;

// docs/rules/units.md section 4. Attack (slot 2) advances once per think_ms.
// Dying (state 0x16, slot 4) advances when now - stamp > 33.
// Bleeding (state 0x17) advances the pool when now - stamp >= 121, then holds
// past 15000 ms. Fading (state 0x18) steps a counter every >= 1001 ms.
inline constexpr int kDeathFrameMs = 33;
inline constexpr int kBleedFrameMs = 121;
inline constexpr int kBleedHoldMs = 15000;
inline constexpr int kFadeStepMs = 1001;

// The loader writes 220 into +0xa1. Used here as the effect frame period.
// provisional, decoder guess.
inline constexpr int kEffectFrameMs = 220;

// Used when beatdown.exe is missing, short, unreadable, or row 0 does not match.
// provisional, not decoded yet. These are not the game's numbers.
inline constexpr uint16_t kPlaceholderThinkMs = 70;
inline constexpr uint16_t kPlaceholderWalkFrameMs = 100;
inline constexpr uint16_t kPlaceholderRunFrameMs = 40;
inline constexpr uint16_t kPlaceholderIdleFrameMs = 80;
inline constexpr uint16_t kPlaceholderWalkStepMs = 200;
inline constexpr uint16_t kPlaceholderRunStepMs = 90;
inline constexpr uint16_t kPlaceholderIdlePauseMs = 500;

// A stored period of 0 would advance on every check. Clamped at use.
// provisional, decoder guess.
inline constexpr int kMinFramePeriodMs = 1;

struct UnitPlace {
  int cell_x = 0;
  int cell_y = 0;
  int qx = 0;
  int qy = 0;
  int left = 0;
  int top = 0;
};

struct UnitTimingRow {
  uint16_t think_ms = 0;
  uint16_t walk_frame_ms = 0;
  uint16_t run_frame_ms = 0;
  uint16_t idle_frame_ms = 0;
  uint16_t walk_step_ms = 0;
  uint16_t run_step_ms = 0;
  uint16_t idle_pause_ms = 0;
  // docs/rules/units.md section 2. The row is 26 bytes, not 13 uniform words:
  // +0x0f attack class, +0x10 defense, +0x12 attack, +0x14 max hp, +0x18 cash cap.
  uint8_t attack_class = 0;
  uint8_t defense = 0;
  uint16_t attack = 0;
  uint16_t max_hp = 0;
  uint16_t cash_cap = 0;
};

// Shipped type table. docs/rules/units.md section 3. Used when beatdown.exe is
// absent so combat, cash and the walk-speed check still have the real numbers.
// Animation periods in PlaceholderTiming stay provisional; these columns do not.
struct ShippedType {
  uint8_t attack_class;
  uint16_t think_ms;
  uint16_t walk_frame_ms;
  uint16_t run_frame_ms;
  uint16_t idle_frame_ms;
  uint16_t walk_step_ms;
  uint16_t run_step_ms;
  uint16_t idle_pause_ms;
  uint8_t defense;
  uint16_t attack;
  uint16_t max_hp;
  uint16_t cash_cap;
};

inline constexpr ShippedType kShippedTypes[kUnitTimingRows] = {
    {3, 60, 63, 62, 80, 290, 220, 20000, 5, 20, 120, 1500},
    {1, 80, 62, 62, 90, 360, 300, 20000, 7, 14, 80, 3000},
    {7, 60, 72, 72, 80, 360, 300, 20000, 9, 28, 180, 1500},
    {5, 120, 62, 62, 80, 320, 260, 1, 0, 60, 80, 600},
    {2, 90, 57, 62, 80, 270, 150, 20000, 2, 15, 80, 300},
    {4, 90, 62, 62, 80, 360, 300, 20000, 3, 38, 70, 300},
    {6, 50, 64, 62, 90, 290, 210, 10000, 6, 2, 80, 300},
    {7, 80, 62, 62, 80, 360, 300, 20000, 8, 14, 100, 600},
    {7, 90, 62, 62, 80, 360, 280, 20000, 8, 20, 110, 600},
    {1, 90, 62, 62, 80, 310, 250, 20000, 6, 20, 130, 300},
    {0, 90, 62, 62, 80, 600, 600, 20000, 0, 0, 280, 0},
    {1, 90, 64, 58, 80, 620, 270, 20000, 1, 12, 60, 100},
    {7, 90, 62, 62, 80, 560, 280, 20000, 2, 8, 50, 160},
    {7, 90, 62, 62, 80, 560, 280, 20000, 1, 12, 52, 100},
    {0, 90, 68, 59, 80, 580, 260, 12000, 0, 4, 60, 1000},
    {0, 90, 62, 62, 80, 360, 300, 20000, 2, 12, 32000, 3200},
    {2, 90, 62, 60, 80, 440, 260, 12000, 8, 16, 350, 600},
    {7, 80, 62, 62, 80, 660, 600, 20000, 10, 16, 32000, 600},
};

// docs/rules/units.md: walk_step_ms is ms per cell, diagonals included.
inline double CellsPerSecond(int step_ms) {
  if (step_ms <= 0) {
    return 0;
  }
  return 1000.0 / static_cast<double>(step_ms);
}

struct UnitTiming {
  bool from_exe = false;
  std::array<UnitTimingRow, kUnitTimingRows> rows{};

  const UnitTimingRow& ForType(int type) const {
    if (type < 0 || type >= kUnitTimingRows) {
      return rows[0];
    }
    return rows[static_cast<size_t>(type)];
  }
};

struct ActionChoice {
  int slot = 0;
  bool lock_corpse = false;
  bool bloodspt = false;
  bool known = true;
};

struct DemoPose {
  int slot = 0;
  int dir = 0;
  int frame = 0;
  bool corpse = false;
  bool blood = false;
  bool molotov = false;
  int overlay_frame = 0;
};

struct AnimSheet {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> pixels;
  int frame[kBankSlots][kBankDirs]{};
  int period_ms[kBankSlots]{};
  bool attack_muzzle = false;
  std::string label;
};

struct UnitRequest {
  bool draw = false;
  bool required = false;
  bool demo = false;
};

struct UnitPose {
  int slot = -1;
  int world_x = 0;
  int world_y = 0;
  int facing = 0;
  int frame = 0;
  int state = 0;
  bool running = false;
  bool selected = false;
  // When set, the frame is the live clock (idle pause included), not AnimFrame.
  bool live_frame = false;
  int hp = 0;
  int max_hp = 0;
  bool splash = false;
  int splash_frame = 0;
};

// owner 0-3, type 0-9 -> bank owner*10 + type.
// owner 4, type 10-17 -> bank 30 + type (banks 40-47).
// docs/formats/map-objects.md. Returns -1 when the pair is not in that table.
int UnitBank(int owner, int type);

UnitPlace PlaceUnit(int world_x, int world_y, int tile_z);

// A frame advances when now - last > period (docs/rules/units.md section 4),
// last starting at 0 and then stepping by the period. inclusive is the
// bleeding test, now - last >= period.
int64_t FramesAdvanced(int64_t now, int period, bool inclusive = false);
int AnimFrame(int start, int64_t now, int period, bool inclusive = false);
int PeriodForSlot(const UnitTimingRow& row, int slot);

// Selection outline colour. Same value the unit layer strokes.
inline constexpr Color kSelectColor{244, 208, 63, 255};

// Gang banks leave slot 3 empty (sprite-container.md). A running gang unit
// keeps the walk slot. provisional, decoder guess.
ActionChoice ChooseAction(int state, bool running, bool bank_has_run);

DemoPose DemoPoseAt(const UnitTimingRow& row, int64_t now, int base_dir);

UnitTiming PlaceholderTiming();
UnitTiming ShippedTiming();
Result<UnitTiming> ParseUnitTiming(const uint8_t* exe, size_t size);

struct UnitLoad {
  bool missing = false;
  std::string error;
  std::string note;
};

class UnitLayer {
 public:
  bool on = false;
  bool demo = false;
  bool timing_from_exe = false;
  std::string timing_note;
  int used = 0;

  std::string Bind(const MissionMap& map, const Tileset& tiles);
  void ApplyPoses(const std::vector<UnitPose>& poses, const Tileset& tiles, const MissionMap& map);
  void GrowBounds(int& min_x, int& min_y, int& max_x, int& max_y) const;

  std::string PaintCell(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale, int cell_x,
                        int cell_y, int tile_z, int64_t time_ms, const Palette& palette) const;

  const UnitTiming& timing() const { return timing_; }
  int bank_count() const { return static_cast<int>(banks_.size()); }
  const std::vector<Frame>& blood() const { return blood_; }
  const std::vector<Frame>& bloodspt() const { return bloodspt_; }
  const std::vector<Frame>& molotov() const { return molotov_; }
  const Palette& palette() const { return palette_; }

  std::string TakeBanks(std::vector<std::vector<FrameRecord>> banks, std::vector<Frame> blood,
                        std::vector<Frame> bloodspt, std::vector<Frame> molotov, UnitTiming timing, Palette palette);

  friend Result<AnimSheet> RenderAnimSheet(const UnitLayer& layer, int bank, int64_t time_ms);

 private:
  struct View {
    int slot = -1;
    int world_x = 0;
    int world_y = 0;
    int cell_x = 0;
    int cell_y = 0;
    int file_z = 0;
    int state = 0;
    int owner = 0;
    int type = 0;
    int facing = 0;
    int frame = 0;
    bool live_frame = false;
    bool running = false;
    bool selected = false;
    int hp = 0;
    int max_hp = 0;
    bool splash = false;
    int splash_frame = 0;
    int effect_kind = 0;
    int effect_frame = 0;
    int bank = 0;
  };

  struct Slot {
    bool ready = false;
    Frame frame;
  };

  const Frame* Sprite(int bank, int slot, int dir, int frame, int layer, std::string& error) const;
  bool BankHasRun(int bank) const;

  std::vector<std::vector<FrameRecord>> banks_;
  std::vector<uint8_t> has_run_;
  mutable std::vector<std::vector<Slot>> cache_;
  std::vector<Frame> blood_;
  std::vector<Frame> bloodspt_;
  std::vector<Frame> molotov_;
  UnitTiming timing_;
  Palette palette_;
  std::vector<View> views_;
  std::vector<int> slot_view_;
  std::vector<std::vector<int>> cells_;
  int grid_w_ = 0;
  int grid_h_ = 0;
};

// A missing, short, unreadable, or unmatched timing table logs one warning and
// leaves the layer on the placeholder periods. It does not fail the load.
UnitLoad LoadUnitLayer(UnitLayer& layer, const std::string& beside, const std::string& root);

Result<AnimSheet> RenderAnimSheet(const UnitLayer& layer, int bank, int64_t time_ms);

} // namespace bd
