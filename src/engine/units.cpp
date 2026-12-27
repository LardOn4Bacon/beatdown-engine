#include "engine/units.hpp"

#include "engine/binary.hpp"
#include "engine/datadir.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <filesystem>

namespace bd {
namespace {

constexpr Color kHealthFill{20, 180, 40, 255};
constexpr Color kHealthBack{40, 16, 16, 255};
constexpr Color kSheetBg{40, 40, 40, 255};

int FloorDiv(int value, int scale) {
  if (scale <= 1) {
    return value;
  }
  if (value >= 0) {
    return value / scale;
  }
  return -(((-value) + scale - 1) / scale);
}

std::string FindAsset(const std::string& beside, const std::string& root, const std::string& name, std::string& error) {
  auto in_dir = [](const std::string& dir, const std::string& filename) -> std::string {
    if (dir.empty()) {
      return {};
    }
    const ResolvedPath hit = FindFileInDir(dir, filename);
    if (!hit.error.empty()) {
      return {};
    }
    return hit.path;
  };
  if (!beside.empty()) {
    if (const std::string hit = in_dir(beside, name); !hit.empty()) {
      return hit;
    }
    const std::string parent = std::filesystem::path(beside).parent_path().string();
    if (const std::string hit = in_dir(parent, name); !hit.empty()) {
      return hit;
    }
    if (const std::string hit = in_dir((std::filesystem::path(beside) / "res").string(), name); !hit.empty()) {
      return hit;
    }
  }
  if (root.empty()) {
    return {};
  }
  const DataDirList found = FindFilesNamed(root, name);
  if (!found.error.empty()) {
    error = found.error;
    return {};
  }
  if (found.files.empty()) {
    return {};
  }
  const ResolvedPath resolved = ResolveDataFile(root, found.files.front());
  if (!resolved.error.empty()) {
    error = resolved.error;
    return {};
  }
  return resolved.path;
}

Result<std::vector<uint8_t>> ReadAll(const std::string& path) {
  const FileBytes bytes = ReadFileBytes(path);
  if (!bytes.error.empty()) {
    return Result<std::vector<uint8_t>>::Fail(bytes.error);
  }
  return Result<std::vector<uint8_t>>::Success(bytes.bytes);
}

Result<Palette> PaletteFromDat(const std::string& path) {
  auto bytes = ReadAll(path);
  if (!bytes) {
    return Result<Palette>::Fail(bytes.error);
  }
  auto archive = ParseArchive(bytes.value.data(), bytes.value.size());
  if (!archive) {
    return Result<Palette>::Fail(archive.error);
  }
  if (archive.value.entries.size() <= 4) {
    return Result<Palette>::Fail("BEATDOWN.DAT has no bmp entry 4");
  }
  const ArchiveEntry& entry = archive.value.entries[4];
  if (entry.kind != ArchiveEntry::Kind::Bmp || !entry.error.empty() || entry.image.palette.colors.empty()) {
    return Result<Palette>::Fail(entry.error.empty() ? "BEATDOWN.DAT entry 4 is not a BMP palette" : entry.error);
  }
  return Result<Palette>::Success(entry.image.palette);
}

Result<std::vector<Frame>> LoadEffect(const std::string& path, int width, int height, const char* name) {
  auto bytes = ReadAll(path);
  if (!bytes) {
    return Result<std::vector<Frame>>::Fail(bytes.error);
  }
  auto parsed = ParseCsp(bytes.value.data(), bytes.value.size(), width, height);
  if (!parsed) {
    return Result<std::vector<Frame>>::Fail(std::string(name) + ": " + parsed.error);
  }
  if (parsed.value.records_per_group != kEffectGroupSize) {
    return Result<std::vector<Frame>>::Fail(std::string(name) + " group size is " +
                                             std::to_string(parsed.value.records_per_group) + ", expected 8");
  }
  return Result<std::vector<Frame>>::Success(std::move(parsed.value.frames));
}

void Plot(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale, int world_x, int world_y,
          Color color) {
  if (pixels == nullptr || scale < 1) {
    return;
  }
  const int rel_x = world_x - origin_x;
  const int rel_y = world_y - origin_y;
  if (scale > 1 && (rel_x < 0 || rel_y < 0 || (rel_x % scale) != 0 || (rel_y % scale) != 0)) {
    return;
  }
  const int dx = FloorDiv(rel_x, scale);
  const int dy = FloorDiv(rel_y, scale);
  if (dx < 0 || dy < 0 || dx >= dest_w || dy >= dest_h) {
    return;
  }
  uint8_t* out = pixels + (static_cast<size_t>(dy) * static_cast<size_t>(dest_w) + static_cast<size_t>(dx)) * 4;
  out[0] = color.r;
  out[1] = color.g;
  out[2] = color.b;
  out[3] = 255;
}

void BlitColor(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale, int left, int top,
               int width, int height, Color color) {
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      Plot(pixels, dest_w, dest_h, origin_x, origin_y, scale, left + x, top + y, color);
    }
  }
}

std::string BlitFrame(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale, int left, int top,
                      const Frame& frame, const Palette& palette) {
  if (frame.empty || frame.width <= 0 || frame.height <= 0) {
    return {};
  }
  if (static_cast<int>(frame.pixels.size()) < frame.width * frame.height) {
    return "unit frame is missing pixels";
  }
  const Color* colors = palette.colors.data();
  const size_t color_count = palette.colors.size();
  if (scale == 1 && pixels != nullptr) {
    const int x0 = std::max(0, origin_x - left);
    const int y0 = std::max(0, origin_y - top);
    const int x1 = std::min(frame.width, origin_x + dest_w - left);
    const int y1 = std::min(frame.height, origin_y + dest_h - top);
    for (int py = y0; py < y1; ++py) {
      const int16_t* src = frame.pixels.data() + static_cast<size_t>(py * frame.width);
      uint8_t* dst = pixels + (static_cast<size_t>(top + py - origin_y) * static_cast<size_t>(dest_w) +
                               static_cast<size_t>(left + x0 - origin_x)) *
                                  4;
      for (int px = x0; px < x1; ++px) {
        const int16_t sample = src[px];
        if (sample < 0) {
          dst += 4;
          continue;
        }
        if (sample > 255 || static_cast<size_t>(sample) >= color_count) {
          return "unit palette index " + std::to_string(sample) + " is outside the game palette";
        }
        const Color color = colors[static_cast<size_t>(sample)];
        dst[0] = color.r;
        dst[1] = color.g;
        dst[2] = color.b;
        dst[3] = 255;
        dst += 4;
      }
    }
    return {};
  }
  for (int py = 0; py < frame.height; ++py) {
    for (int px = 0; px < frame.width; ++px) {
      const int16_t sample = frame.pixels[static_cast<size_t>(py * frame.width + px)];
      if (sample < 0) {
        continue;
      }
      if (sample > 255 || static_cast<size_t>(sample) >= color_count) {
        return "unit palette index " + std::to_string(sample) + " is outside the game palette";
      }
      const Color color = colors[static_cast<size_t>(sample)];
      Plot(pixels, dest_w, dest_h, origin_x, origin_y, scale, left + px, top + py, color);
    }
  }
  return {};
}

int WrappedIndex(int start, int64_t now, int period, int count) {
  if (count <= 0) {
    return -1;
  }
  if (start < 0) {
    start = 0;
  }
  const int64_t adv = FramesAdvanced(now, period);
  return static_cast<int>((static_cast<int64_t>(start) + adv) % count);
}

} // namespace

int UnitBank(int owner, int type) {
  if (owner >= 0 && owner <= 3 && type >= 0 && type <= 9) {
    return owner * 10 + type;
  }
  if (owner == 4 && type >= 10 && type <= 17) {
    return 30 + type;
  }
  return -1;
}

UnitPlace PlaceUnit(int world_x, int world_y, int tile_z) {
  UnitPlace place;
  if (world_x < 0) {
    world_x = 0;
  }
  if (world_y < 0) {
    world_y = 0;
  }
  place.cell_x = world_x / kUnitSubcell;
  place.cell_y = world_y / kUnitSubcell;
  const int fx = world_x % kUnitSubcell;
  const int fy = world_y % kUnitSubcell;
  place.qx = (place.cell_x - place.cell_y) * 32;
  const int diamond_top = (place.cell_x + place.cell_y) * 24;
  place.qy = diamond_top - tile_z;
  place.left = place.qx + ((fx - fy) * 32) / kUnitSubcell - kUnitPlaceDx;
  place.top = place.qy + ((fx + fy) * 24) / kUnitSubcell + kUnitPlaceDy;
  return place;
}

int64_t FramesAdvanced(int64_t now, int period, bool inclusive) {
  if (period < kMinFramePeriodMs) {
    period = kMinFramePeriodMs;
  }
  if (now <= 0) {
    return 0;
  }
  if (inclusive) {
    return now / static_cast<int64_t>(period);
  }
  return (now - 1) / static_cast<int64_t>(period);
}

int AnimFrame(int start, int64_t now, int period, bool inclusive) {
  if (start < 0) {
    start = 0;
  }
  return static_cast<int>((static_cast<int64_t>(start) + FramesAdvanced(now, period, inclusive)) % kBankFrames);
}

int PeriodForSlot(const UnitTimingRow& row, int slot) {
  int period = row.walk_frame_ms;
  if (slot == 0) {
    period = row.idle_frame_ms;
  } else if (slot == 1) {
    period = row.walk_frame_ms;
  } else if (slot == 2) {
    // docs/rules/units.md section 4: one attack frame per think_ms.
    period = row.think_ms;
  } else if (slot == 3) {
    period = row.run_frame_ms;
  } else if (slot == 4) {
    // docs/rules/units.md section 4: dying frames advance after 33 ms.
    period = kDeathFrameMs;
  }
  if (period < kMinFramePeriodMs) {
    period = kMinFramePeriodMs;
  }
  return period;
}

ActionChoice ChooseAction(int state, bool running, bool bank_has_run) {
  ActionChoice choice;
  if (state == 0x17 || state == 0x18) {
    // decoder answer 2026-12-07, spec PR pending: bloodspt[dir*8+frame] plus slot 4 frame 7.
    choice.slot = 4;
    choice.lock_corpse = true;
    choice.bloodspt = true;
    return choice;
  }
  if (state == 0x16) {
    choice.slot = 4;
    return choice;
  }
  if (state == 3 || state == 4) {
    choice.slot = 2;
    return choice;
  }
  if (state == 1 || state == 2) {
    // Slot 3 is the run cycle and is empty on gang banks. provisional, decoder guess:
    // a running gang unit keeps the walk slot.
    if (running && bank_has_run) {
      choice.slot = 3;
    } else {
      choice.slot = 1;
    }
    return choice;
  }
  if (state != 0) {
    choice.known = false;
  }
  choice.slot = 0;
  return choice;
}

DemoPose DemoPoseAt(const UnitTimingRow& row, int64_t now, int base_dir) {
  struct Seg {
    int slot;
    int period;
    bool corpse;
    bool blood;
    bool molotov;
  };
  const Seg segs[] = {
      {0, row.idle_frame_ms, false, false, false},
      {1, row.walk_frame_ms, false, false, false},
      {2, PeriodForSlot(row, 2), false, false, true},
      {3, row.run_frame_ms, false, false, false},
      {4, PeriodForSlot(row, 4), false, false, false},
      {4, PeriodForSlot(row, 4), true, true, false},
  };
  int64_t cycle = 0;
  int periods[6];
  for (int i = 0; i < 6; ++i) {
    periods[i] = segs[i].period < kMinFramePeriodMs ? kMinFramePeriodMs : segs[i].period;
    cycle += static_cast<int64_t>(periods[i]) * kBankFrames;
  }
  if (cycle < 1) {
    cycle = 1;
  }
  if (now < 0) {
    now = 0;
  }
  const int64_t turns = now / cycle;
  int64_t local = now % cycle;
  DemoPose pose;
  const int dir = base_dir % kBankDirs;
  pose.dir = (dir + static_cast<int>(turns % kBankDirs) + kBankDirs) % kBankDirs;
  for (int i = 0; i < 6; ++i) {
    const int64_t len = static_cast<int64_t>(periods[i]) * kBankFrames;
    if (local >= len) {
      local -= len;
      continue;
    }
    pose.slot = segs[i].slot;
    pose.overlay_frame = static_cast<int>(FramesAdvanced(local, periods[i]) % kBankFrames);
    pose.frame = segs[i].corpse ? (kBankFrames - 1) : pose.overlay_frame;
    pose.corpse = segs[i].corpse;
    pose.blood = segs[i].blood;
    pose.molotov = segs[i].molotov;
    return pose;
  }
  return pose;
}

UnitTiming ShippedTiming() {
  UnitTiming timing;
  for (int i = 0; i < kUnitTimingRows; ++i) {
    const ShippedType& src = kShippedTypes[i];
    UnitTimingRow& row = timing.rows[static_cast<size_t>(i)];
    row.think_ms = src.think_ms;
    row.walk_frame_ms = src.walk_frame_ms;
    row.run_frame_ms = src.run_frame_ms;
    row.idle_frame_ms = src.idle_frame_ms;
    row.walk_step_ms = src.walk_step_ms;
    row.run_step_ms = src.run_step_ms;
    row.idle_pause_ms = src.idle_pause_ms;
    row.attack_class = src.attack_class;
    row.defense = src.defense;
    row.attack = src.attack;
    row.max_hp = src.max_hp;
    row.cash_cap = src.cash_cap;
  }
  return timing;
}

UnitTiming PlaceholderTiming() {
  UnitTiming timing;
  const UnitTiming shipped = ShippedTiming();
  for (int i = 0; i < kUnitTimingRows; ++i) {
    UnitTimingRow& row = timing.rows[static_cast<size_t>(i)];
    row.think_ms = kPlaceholderThinkMs;
    row.walk_frame_ms = kPlaceholderWalkFrameMs;
    row.run_frame_ms = kPlaceholderRunFrameMs;
    row.idle_frame_ms = kPlaceholderIdleFrameMs;
    row.walk_step_ms = kPlaceholderWalkStepMs;
    row.run_step_ms = kPlaceholderRunStepMs;
    row.idle_pause_ms = kPlaceholderIdlePauseMs;
    // Combat columns are the shipped table. The animation periods above are not.
    const UnitTimingRow& real = shipped.rows[static_cast<size_t>(i)];
    row.attack_class = real.attack_class;
    row.defense = real.defense;
    row.attack = real.attack;
    row.max_hp = real.max_hp;
    row.cash_cap = real.cash_cap;
  }
  return timing;
}

Result<UnitTiming> ParseUnitTiming(const uint8_t* exe, size_t size) {
  const size_t bytes = static_cast<size_t>(kUnitTimingBytes);
  const size_t offset = static_cast<size_t>(kUnitTimingFileOffset);
  if (exe == nullptr || offset > size || bytes > size - offset) {
    return Result<UnitTiming>::Fail("beatdown.exe is " + std::to_string(exe == nullptr ? 0 : size) +
                                   " bytes; the unit timing table needs " + std::to_string(offset + bytes) +
                                   " bytes");
  }
  UnitTiming timing;
  timing.from_exe = true;
  for (int row = 0; row < kUnitTimingRows; ++row) {
    uint16_t words[kUnitTimingWords] = {};
    const size_t base = offset + static_cast<size_t>(row) * static_cast<size_t>(kUnitTimingWords) * 2;
    for (int word = 0; word < kUnitTimingWords; ++word) {
      if (!ReadU16(exe, size, base + static_cast<size_t>(word) * 2, words[word])) {
        return Result<UnitTiming>::Fail("unit timing word could not be read");
      }
    }
    if (row == 0) {
      for (int word = 0; word < kUnitTimingSignatureWords; ++word) {
        if (words[word] != kUnitTimingSignature[word]) {
          return Result<UnitTiming>::Fail(
              "unit timing row 0 does not start with 60,63,62,80,290,220,20000");
        }
      }
    }
    UnitTimingRow& out = timing.rows[static_cast<size_t>(row)];
    out.think_ms = words[kTimingWordThink];
    out.walk_frame_ms = words[kTimingWordWalkFrame];
    out.run_frame_ms = words[kTimingWordRunFrame];
    out.idle_frame_ms = words[kTimingWordIdleFrame];
    out.walk_step_ms = words[kTimingWordWalkStep];
    out.run_step_ms = words[kTimingWordRunStep];
    out.idle_pause_ms = words[kTimingWordIdlePause];
    // +0x0e is unused. +0x0f is the attack class (high byte of word 7).
    out.attack_class = static_cast<uint8_t>(words[7] >> 8);
    out.defense = static_cast<uint8_t>(words[8] & 0xff);
    out.attack = words[9];
    out.max_hp = words[10];
    out.cash_cap = words[12];
  }
  return Result<UnitTiming>::Success(std::move(timing));
}

std::string UnitLayer::TakeBanks(std::vector<std::vector<FrameRecord>> banks, std::vector<Frame> blood,
                                 std::vector<Frame> bloodspt, std::vector<Frame> molotov, UnitTiming timing,
                                 Palette palette) {
  banks_ = std::move(banks);
  blood_ = std::move(blood);
  bloodspt_ = std::move(bloodspt);
  molotov_ = std::move(molotov);
  timing_ = std::move(timing);
  timing_from_exe = timing_.from_exe;
  palette_ = std::move(palette);
  has_run_.assign(banks_.size(), 0);
  cache_.assign(banks_.size(), {});
  for (size_t bank = 0; bank < banks_.size(); ++bank) {
    if (static_cast<int>(banks_[bank].size()) != kBankRecordCount) {
      return "alforno.23 bank " + std::to_string(bank) + " does not have 768 frame records";
    }
    cache_[bank].resize(kBankRecordCount);
    for (int dir = 0; dir < kBankDirs && has_run_[bank] == 0; ++dir) {
      for (int frame = 0; frame < kBankFrames && has_run_[bank] == 0; ++frame) {
        for (int layer = 0; layer < kBankLayers; ++layer) {
          const int index = BankRecordIndex(3, dir, frame, layer);
          if (!banks_[bank][static_cast<size_t>(index)].empty) {
            has_run_[bank] = 1;
            break;
          }
        }
      }
    }
  }
  return {};
}

bool UnitLayer::BankHasRun(int bank) const {
  return bank >= 0 && static_cast<size_t>(bank) < has_run_.size() && has_run_[static_cast<size_t>(bank)] != 0;
}

const Frame* UnitLayer::Sprite(int bank, int slot, int dir, int frame, int layer, std::string& error) const {
  if (bank < 0 || static_cast<size_t>(bank) >= banks_.size()) {
    error = "sprite bank " + std::to_string(bank) + " is outside alforno.23";
    return nullptr;
  }
  if (slot < 0 || slot >= kBankSlots || dir < 0 || dir >= kBankDirs || frame < 0 || frame >= kBankFrames ||
      layer < 0 || layer >= kBankLayers) {
    error = "sprite slot, direction, or frame is outside the bank";
    return nullptr;
  }
  const int index = BankRecordIndex(slot, dir, frame, layer);
  Slot& cached = cache_[static_cast<size_t>(bank)][static_cast<size_t>(index)];
  if (!cached.ready) {
    auto decoded = DecodeBankRecord(banks_[static_cast<size_t>(bank)][static_cast<size_t>(index)], kAlfornoWidth,
                                    kAlfornoHeight);
    if (!decoded) {
      error = "alforno.23 bank " + std::to_string(bank) + " frame " + std::to_string(index) + ": " + decoded.error;
      return nullptr;
    }
    cached.frame = std::move(decoded.value);
    cached.ready = true;
  }
  return &cached.frame;
}

std::string UnitLayer::Bind(const MissionMap& map, const Tileset& tiles) {
  views_.clear();
  slot_view_.assign(kMapUnits, -1);
  grid_w_ = map.width;
  grid_h_ = map.height;
  if (grid_w_ < 0) {
    grid_w_ = 0;
  }
  if (grid_h_ < 0) {
    grid_h_ = 0;
  }
  cells_.assign(static_cast<size_t>(grid_w_) * static_cast<size_t>(grid_h_), {});
  if (tiles.defs.size() != static_cast<size_t>(kTileDefs)) {
    return "tileset does not have 1024 definitions";
  }
  for (int i = 0; i < static_cast<int>(map.units.size()); ++i) {
    const MapUnit& unit = map.units[static_cast<size_t>(i)];
    if (!unit.used) {
      continue;
    }
    const int bank = UnitBank(unit.owner, unit.type);
    if (bank < 0) {
      return "unit " + std::to_string(i) + " owner " + std::to_string(unit.owner) + " type " +
             std::to_string(unit.type) + " has no sprite bank";
    }
    if (bank >= bank_count()) {
      return "unit " + std::to_string(i) + " bank " + std::to_string(bank) + " is outside alforno.23 (" +
             std::to_string(bank_count()) + " banks)";
    }
    if (unit.facing >= kBankDirs) {
      return "unit " + std::to_string(i) + " facing is outside 0..7";
    }
    if (unit.frame >= kBankFrames) {
      return "unit " + std::to_string(i) + " frame is outside 0..7";
    }
    const int cx = static_cast<int>(unit.x / kUnitSubcell);
    const int cy = static_cast<int>(unit.y / kUnitSubcell);
    if (cx < 0 || cy < 0 || cx >= grid_w_ || cy >= grid_h_ || cx >= kMapGrid || cy >= kMapGrid) {
      continue;
    }
    View view;
    view.slot = i;
    view.world_x = unit.x;
    view.world_y = unit.y;
    view.cell_x = cx;
    view.cell_y = cy;
    view.file_z = tiles.defs[static_cast<size_t>(map.Cell(cx, cy))].z;
    view.state = unit.state;
    view.owner = unit.owner;
    view.type = unit.type;
    view.facing = unit.facing;
    view.frame = unit.frame;
    view.running = unit.running != 0;
    view.selected = unit.selected != 0;
    view.hp = unit.hp;
    view.max_hp = unit.max_hp;
    view.effect_kind = unit.effect_kind;
    view.effect_frame = unit.effect_frame;
    view.bank = bank;
    slot_view_[static_cast<size_t>(i)] = static_cast<int>(views_.size());
    cells_[static_cast<size_t>(cy * grid_w_ + cx)].push_back(static_cast<int>(views_.size()));
    views_.push_back(view);
  }
  used = static_cast<int>(views_.size());
  on = true;
  return {};
}

void UnitLayer::ApplyPoses(const std::vector<UnitPose>& poses, const Tileset& tiles, const MissionMap& map) {
  if (!on || grid_w_ <= 0 || grid_h_ <= 0) {
    return;
  }
  for (const UnitPose& pose : poses) {
    if (pose.slot < 0 || pose.slot >= static_cast<int>(slot_view_.size())) {
      continue;
    }
    const int view_index = slot_view_[static_cast<size_t>(pose.slot)];
    if (view_index < 0 || view_index >= static_cast<int>(views_.size())) {
      continue;
    }
    View& view = views_[static_cast<size_t>(view_index)];
    int world_x = pose.world_x;
    int world_y = pose.world_y;
    if (world_x < 0) {
      world_x = 0;
    }
    if (world_y < 0) {
      world_y = 0;
    }
    const int cx = world_x / kUnitSubcell;
    const int cy = world_y / kUnitSubcell;
    if (cx != view.cell_x || cy != view.cell_y) {
      if (view.cell_x >= 0 && view.cell_y >= 0 && view.cell_x < grid_w_ && view.cell_y < grid_h_) {
        std::vector<int>& old = cells_[static_cast<size_t>(view.cell_y * grid_w_ + view.cell_x)];
        old.erase(std::remove(old.begin(), old.end(), view_index), old.end());
      }
      view.cell_x = cx;
      view.cell_y = cy;
      if (cx >= 0 && cy >= 0 && cx < grid_w_ && cy < grid_h_) {
        cells_[static_cast<size_t>(cy * grid_w_ + cx)].push_back(view_index);
        if (cx < kMapGrid && cy < kMapGrid && cx < map.width && cy < map.height) {
          const int id = map.Cell(cx, cy);
          if (id >= 0 && static_cast<size_t>(id) < tiles.defs.size()) {
            view.file_z = tiles.defs[static_cast<size_t>(id)].z;
          }
        }
      }
    }
    view.world_x = world_x;
    view.world_y = world_y;
    view.facing = pose.facing;
    view.frame = pose.frame;
    view.live_frame = pose.live_frame;
    view.state = pose.state;
    view.running = pose.running;
    view.selected = pose.selected;
    view.hp = pose.hp;
    view.max_hp = pose.max_hp;
    view.splash = pose.splash;
    view.splash_frame = pose.splash_frame;
  }
}

void UnitLayer::GrowBounds(int& min_x, int& min_y, int& max_x, int& max_y) const {
  for (const View& view : views_) {
    const UnitPlace place = PlaceUnit(view.world_x, view.world_y, view.file_z);
    const int x0 = place.left - kMolotovShiftX;
    const int y0 = place.top - kMolotovShiftY;
    const int x1 = place.left + kAlfornoWidth;
    const int y1 = place.top + kAlfornoHeight;
    min_x = std::min(min_x, x0);
    min_y = std::min(min_y, y0);
    max_x = std::max(max_x, x1);
    max_y = std::max(max_y, y1);
  }
}

std::string UnitLayer::PaintCell(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale,
                                 int cell_x, int cell_y, int tile_z, int64_t time_ms, const Palette& palette) const {
  if (!on || pixels == nullptr) {
    return {};
  }
  if (scale < 1) {
    scale = 1;
  }
  if (cell_x < 0 || cell_y < 0 || cell_x >= grid_w_ || cell_y >= grid_h_) {
    return {};
  }
  const std::vector<int>& list = cells_[static_cast<size_t>(cell_y * grid_w_ + cell_x)];
  for (int index : list) {
    const View& view = views_[static_cast<size_t>(index)];
    const bool has_run = BankHasRun(view.bank);
    ActionChoice action = ChooseAction(view.state, view.running, has_run);
    int slot = action.slot;
    int dir = view.facing;
    int frame = view.frame;
    bool bloodspt = action.bloodspt;
    bool blood = false;
    bool molotov = false;
    int pool_frame = view.frame;
    int blood_index = view.effect_frame;
    int molotov_index = view.effect_frame;
    if (demo) {
      DemoPose pose = DemoPoseAt(timing_.ForType(view.type), time_ms, view.facing);
      if (pose.slot == 3 && !pose.corpse && !has_run) {
        pose.slot = 1;
      }
      slot = pose.slot;
      dir = pose.dir;
      frame = pose.frame;
      bloodspt = pose.corpse;
      blood = pose.blood;
      molotov = pose.molotov;
      pool_frame = pose.overlay_frame;
      blood_index = pose.overlay_frame;
      molotov_index = pose.dir * kBankFrames + pose.overlay_frame;
    } else if (view.state >= 0xFE) {
      continue;
    } else if (view.live_frame) {
      frame = view.frame;
      if (view.state == 0x17 || view.state == 0x18) {
        pool_frame = view.state == 0x18 ? (kBankFrames - 1) : view.frame;
        if (pool_frame < 0) {
          pool_frame = 0;
        }
        if (pool_frame >= kBankFrames) {
          pool_frame = kBankFrames - 1;
        }
        frame = kBankFrames - 1;
      } else if (frame < 0 || frame >= kBankFrames) {
        frame = 0;
      }
      if (view.splash && !blood_.empty()) {
        blood = true;
        blood_index = view.splash_frame;
        if (blood_index < 0) {
          blood_index = 0;
        }
        if (blood_index >= static_cast<int>(blood_.size())) {
          blood_index = static_cast<int>(blood_.size()) - 1;
        }
      }
    } else if (view.state == 0x18) {
      // Fading holds the last blood pool and the last dying frame.
      frame = kBankFrames - 1;
      pool_frame = kBankFrames - 1;
    } else {
      int period = PeriodForSlot(timing_.ForType(view.type), action.lock_corpse ? 4 : slot);
      bool inclusive = false;
      if (view.state == 0x17) {
        period = kBleedFrameMs;
        inclusive = true;
      }
      if (action.lock_corpse) {
        frame = kBankFrames - 1;
        pool_frame = AnimFrame(view.frame, time_ms, period, inclusive);
      } else {
        frame = AnimFrame(view.frame, time_ms, period, inclusive);
      }
      // provisional, decoder guess: effect kind 1 is blood.csp, kind 2 is molotov.csp.
      // Kind 3 is not decoded yet. +0x91 is not used.
      if (view.effect_kind == 1) {
        blood = true;
        blood_index = WrappedIndex(view.effect_frame, time_ms, kEffectFrameMs, static_cast<int>(blood_.size()));
      } else if (view.effect_kind == 2) {
        molotov = true;
        molotov_index = WrappedIndex(view.effect_frame, time_ms, kEffectFrameMs, static_cast<int>(molotov_.size()));
      }
    }
    const UnitPlace place = PlaceUnit(view.world_x, view.world_y, tile_z);
    std::string error;
    const Frame* sprite = Sprite(view.bank, slot, dir, frame, 0, error);
    if (sprite == nullptr) {
      return error;
    }
    error = BlitFrame(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left, place.top, *sprite, palette);
    if (!error.empty()) {
      return error;
    }
    if (view.selected) {
      const Frame* outline = Sprite(view.bank, slot, dir, frame, 1, error);
      if (outline == nullptr) {
        return error;
      }
      error = BlitFrame(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left, place.top, *outline, palette);
      if (!error.empty()) {
        return error;
      }
    }
    if (bloodspt) {
      const int index = dir * kBankFrames + pool_frame;
      if (index < 0 || index >= static_cast<int>(bloodspt_.size())) {
        return "bloodspt frame " + std::to_string(index) + " is outside the file";
      }
      error = BlitFrame(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left, place.top,
                        bloodspt_[static_cast<size_t>(index)], palette);
      if (!error.empty()) {
        return error;
      }
    }
    if (blood) {
      if (blood_index < 0 || blood_index >= static_cast<int>(blood_.size())) {
        return "blood frame " + std::to_string(blood_index) + " is outside the file";
      }
      error = BlitFrame(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left, place.top,
                        blood_[static_cast<size_t>(blood_index)], palette);
      if (!error.empty()) {
        return error;
      }
    }
    if (molotov) {
      if (molotov_index < 0 || molotov_index >= static_cast<int>(molotov_.size())) {
        return "molotov frame " + std::to_string(molotov_index) + " is outside the file";
      }
      error = BlitFrame(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left - kMolotovShiftX,
                        place.top - kMolotovShiftY, molotov_[static_cast<size_t>(molotov_index)], palette);
      if (!error.empty()) {
        return error;
      }
    }
    if (view.selected) {
      const int x = place.left + kSelectX0;
      const int y = place.top + kSelectY0;
      const int w = kSelectX1 - kSelectX0 + 1;
      const int h = kSelectY1 - kSelectY0 + 1;
      BlitColor(pixels, dest_w, dest_h, origin_x, origin_y, scale, x, y, w, 1, kSelectColor);
      BlitColor(pixels, dest_w, dest_h, origin_x, origin_y, scale, x, y + h - 1, w, 1, kSelectColor);
      BlitColor(pixels, dest_w, dest_h, origin_x, origin_y, scale, x, y, 1, h, kSelectColor);
      BlitColor(pixels, dest_w, dest_h, origin_x, origin_y, scale, x + w - 1, y, 1, h, kSelectColor);
    }
    if (!bloodspt && view.max_hp > 0) {
      int hp = view.hp;
      if (hp < 0) {
        hp = 0;
      }
      if (hp > view.max_hp) {
        hp = view.max_hp;
      }
      const int filled = static_cast<int>((static_cast<long long>(kHealthBarW) * hp) / view.max_hp);
      BlitColor(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left + kHealthBarX, place.top + kHealthBarY,
                kHealthBarW, kHealthBarH, kHealthBack);
      BlitColor(pixels, dest_w, dest_h, origin_x, origin_y, scale, place.left + kHealthBarX, place.top + kHealthBarY,
                filled, kHealthBarH, kHealthFill);
    }
  }
  return {};
}

UnitLoad LoadUnitLayer(UnitLayer& layer, const std::string& beside, const std::string& root) {
  UnitLoad load;
  std::string find_error;
  const std::string alforno = FindAsset(beside, root, "alforno.23", find_error);
  const std::string blood = FindAsset(beside, root, "blood.csp", find_error);
  const std::string bloodspt = FindAsset(beside, root, "bloodspt.csp", find_error);
  const std::string molotov = FindAsset(beside, root, "molotov.csp", find_error);
  if (!find_error.empty()) {
    load.error = find_error;
    return load;
  }
  if (alforno.empty() || blood.empty() || bloodspt.empty() || molotov.empty()) {
    load.missing = true;
    return load;
  }
  auto alforno_bytes = ReadAll(alforno);
  if (!alforno_bytes) {
    load.error = alforno_bytes.error;
    return load;
  }
  auto banks = ParseBankContainer(alforno_bytes.value.data(), alforno_bytes.value.size());
  if (!banks) {
    load.error = banks.error;
    return load;
  }
  auto blood_frames = LoadEffect(blood, kAlfornoWidth, kAlfornoHeight, "blood.csp");
  if (!blood_frames) {
    load.error = blood_frames.error;
    return load;
  }
  auto bloodspt_frames = LoadEffect(bloodspt, kAlfornoWidth, kAlfornoHeight, "bloodspt.csp");
  if (!bloodspt_frames) {
    load.error = bloodspt_frames.error;
    return load;
  }
  auto molotov_frames = LoadEffect(molotov, kMolotovWidth, kMolotovHeight, "molotov.csp");
  if (!molotov_frames) {
    load.error = molotov_frames.error;
    return load;
  }
  const std::string dat = FindAsset(beside, root, "beatdown.dat", find_error);
  if (!find_error.empty()) {
    load.error = find_error;
    return load;
  }
  if (dat.empty()) {
    load.error = "game palette is BEATDOWN.DAT entry 4";
    return load;
  }
  auto palette = PaletteFromDat(dat);
  if (!palette) {
    load.error = palette.error;
    return load;
  }
  UnitTiming timing = PlaceholderTiming();
  std::string exe_find_error;
  const std::string exe = FindAsset(beside, root, "beatdown.exe", exe_find_error);
  std::string timing_why;
  if (!exe_find_error.empty()) {
    timing_why = exe_find_error;
  } else if (exe.empty()) {
    timing_why = "beatdown.exe not found";
  } else {
    auto exe_bytes = ReadAll(exe);
    if (!exe_bytes) {
      timing_why = exe_bytes.error;
    } else {
      auto parsed = ParseUnitTiming(exe_bytes.value.data(), exe_bytes.value.size());
      if (!parsed) {
        timing_why = parsed.error;
      } else {
        timing = std::move(parsed.value);
        layer.timing_note = "beatdown.exe";
      }
    }
  }
  if (!timing_why.empty()) {
    Log("unit timing: " + timing_why + "; using placeholder periods");
    layer.timing_note = "placeholder periods";
  }
  const std::string took = layer.TakeBanks(std::move(banks.value.banks), std::move(blood_frames.value),
                                           std::move(bloodspt_frames.value), std::move(molotov_frames.value),
                                           std::move(timing), std::move(palette.value));
  if (!took.empty()) {
    load.error = took;
    return load;
  }
  if (layer.timing_note.empty()) {
    layer.timing_note = layer.timing_from_exe ? "beatdown.exe" : "placeholder periods (beatdown.exe not found)";
  }
  load.note = layer.timing_note;
  return load;
}

Result<AnimSheet> RenderAnimSheet(const UnitLayer& layer, int bank, int64_t time_ms) {
  if (bank < 0 || bank >= layer.bank_count()) {
    return Result<AnimSheet>::Fail("anim bank " + std::to_string(bank) + " is outside alforno.23 (" +
                                   std::to_string(layer.bank_count()) + " banks)");
  }
  if (layer.palette().colors.empty()) {
    return Result<AnimSheet>::Fail("game palette is empty");
  }
  int type = bank % 10;
  if (bank >= 40 && bank <= 47) {
    type = bank - 30;
  }
  const UnitTimingRow& row = layer.timing().ForType(type);
  AnimSheet sheet;
  constexpr int kGap = 1;
  sheet.width = kBankDirs * kAlfornoWidth + (kBankDirs - 1) * kGap;
  sheet.height = kBankSlots * kAlfornoHeight + (kBankSlots - 1) * kGap;
  sheet.pixels.assign(static_cast<size_t>(sheet.width) * static_cast<size_t>(sheet.height) * 4, 0);
  for (int i = 0; i < sheet.width * sheet.height; ++i) {
    uint8_t* p = sheet.pixels.data() + static_cast<size_t>(i) * 4;
    p[0] = kSheetBg.r;
    p[1] = kSheetBg.g;
    p[2] = kSheetBg.b;
    p[3] = 255;
  }
  for (int slot = 0; slot < kBankSlots; ++slot) {
    const int period = slot == 5 ? 0 : PeriodForSlot(row, slot);
    sheet.period_ms[slot] = period;
    for (int dir = 0; dir < kBankDirs; ++dir) {
      if (slot == 5) {
        sheet.frame[slot][dir] = -1;
        continue;
      }
      const int frame = AnimFrame(0, time_ms, period);
      sheet.frame[slot][dir] = frame;
      std::string error;
      const Frame* sprite = layer.Sprite(bank, slot, dir, frame, 0, error);
      if (sprite == nullptr) {
        return Result<AnimSheet>::Fail(error);
      }
      if (sprite->empty || sprite->width <= 0 || sprite->height <= 0) {
        continue;
      }
      const int origin_x = dir * (kAlfornoWidth + kGap);
      const int origin_y = slot * (kAlfornoHeight + kGap);
      for (int py = 0; py < sprite->height && py < kAlfornoHeight; ++py) {
        for (int px = 0; px < sprite->width && px < kAlfornoWidth; ++px) {
          const int16_t sample = sprite->pixels[static_cast<size_t>(py * sprite->width + px)];
          if (sample < 0) {
            continue;
          }
          if (sample > 255 || static_cast<size_t>(sample) >= layer.palette().colors.size()) {
            return Result<AnimSheet>::Fail("unit palette index " + std::to_string(sample) +
                                           " is outside the game palette");
          }
          const Color color = layer.palette().colors[static_cast<size_t>(sample)];
          const int dx = origin_x + px;
          const int dy = origin_y + py;
          uint8_t* out =
              sheet.pixels.data() + (static_cast<size_t>(dy) * static_cast<size_t>(sheet.width) + static_cast<size_t>(dx)) * 4;
          out[0] = color.r;
          out[1] = color.g;
          out[2] = color.b;
          out[3] = 255;
        }
      }
    }
  }
  sheet.attack_muzzle = AttackMuzzle(sheet.frame[2][0]);
  sheet.label = "bank=" + std::to_string(bank) + " time=" + std::to_string(time_ms) +
                " idle=" + std::to_string(sheet.frame[0][0]) + " walk=" + std::to_string(sheet.frame[1][0]) +
                " attack=" + std::to_string(sheet.frame[2][0]) + " run=" + std::to_string(sheet.frame[3][0]) +
                " death=" + std::to_string(sheet.frame[4][0]) + " empty=" + std::to_string(sheet.frame[5][0]);
  return Result<AnimSheet>::Success(std::move(sheet));
}

} // namespace bd
