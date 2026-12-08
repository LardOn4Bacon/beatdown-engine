#include "engine/sfx.hpp"

#include "engine/container.hpp"
#include "engine/datadir.hpp"
#include "engine/log.hpp"
#include "engine/mixer.hpp"
#include "engine/pcm.hpp"

#include <cmath>

namespace bd {
namespace {

struct Row {
  SfxId id;
  int entry;
  int copies;
};

// docs/rules/audio-video.md sections 1.3 and 1.5. Entry 24 is absent on purpose.
constexpr Row kRows[] = {
    {SfxId::Gunshot, 38, 2},    {SfxId::Burst, 39, 2},      {SfxId::HeavyShot, 41, 2},
    {SfxId::Flame, 36, 2},      {SfxId::Whoosh, 46, 2},     {SfxId::HitMelee, 40, 2},
    {SfxId::HitQueen, 42, 2},   {SfxId::Explosion, 35, 2},  {SfxId::DeathOther, 34, 2},
    {SfxId::DeathFemale, 33, 2},{SfxId::Click, 32, 2},      {SfxId::Cash, 31, 1},
    {SfxId::Whistle, 48, 1},    {SfxId::UnderAttack, 22, 1},{SfxId::Recruit, 58, 1},
    {SfxId::GiveCash, 47, 1},   {SfxId::AmmoClick, 37, 2},  {SfxId::ShopOpen, 28, 1},
    {SfxId::Nopain, 29, 1},     {SfxId::Crazz, 25, 1},      {SfxId::HealV, 26, 1},
    {SfxId::HealX, 27, 1},      {SfxId::MenuHold, 30, 1},   {SfxId::MenuConfirm, 43, 2},
    {SfxId::MenuClick, 44, 3},  {SfxId::Typing, 45, 2},
};

const Row* Find(SfxId id) {
  for (const Row& row : kRows) {
    if (row.id == id) {
      return &row;
    }
  }
  return nullptr;
}

double FromCentiDb(int centi_db) {
  return std::pow(10.0, static_cast<double>(centi_db) / 2000.0);
}

}  // namespace

int SfxEntry(SfxId id) {
  const Row* row = Find(id);
  return row == nullptr ? -1 : row->entry;
}

int SfxCopies(SfxId id) {
  const Row* row = Find(id);
  return row == nullptr ? 1 : row->copies;
}

const char* SfxName(SfxId id) {
  switch (id) {
    case SfxId::Gunshot:
      return "gunshot";
    case SfxId::Burst:
      return "burst";
    case SfxId::HeavyShot:
      return "heavy";
    case SfxId::Flame:
      return "flame";
    case SfxId::Whoosh:
      return "whoosh";
    case SfxId::HitMelee:
      return "hit-melee";
    case SfxId::HitQueen:
      return "hit-queen";
    case SfxId::Explosion:
      return "explosion";
    case SfxId::DeathOther:
      return "death";
    case SfxId::DeathFemale:
      return "death-female";
    case SfxId::Click:
      return "click";
    case SfxId::Cash:
      return "cash";
    case SfxId::Whistle:
      return "whistle";
    case SfxId::UnderAttack:
      return "under-attack";
    case SfxId::Recruit:
      return "recruit";
    case SfxId::GiveCash:
      return "give-cash";
    case SfxId::AmmoClick:
      return "ammo";
    case SfxId::ShopOpen:
      return "shop";
    case SfxId::Nopain:
      return "nopain";
    case SfxId::Crazz:
      return "crazz";
    case SfxId::HealV:
      return "heal-v";
    case SfxId::HealX:
      return "heal-x";
    case SfxId::MenuHold:
      return "menu-hold";
    case SfxId::MenuConfirm:
      return "menu-confirm";
    case SfxId::MenuClick:
      return "menu-click";
    case SfxId::Typing:
      return "typing";
    case SfxId::Count:
      break;
  }
  return "sfx";
}

PanVolume FlatPan() { return {}; }

PanVolume PositionalPan(int tile_x, int tile_y, int cam_x_px, int cam_y_px, int base_w) {
  const int cam_tx = cam_x_px / 33;
  const int cam_ty = cam_y_px / 33;
  const int mid_x = base_w >= 800 ? 12 : 9;
  const int dx = tile_x - (cam_tx + mid_x);
  const int dy = tile_y - cam_ty;
  const int manhattan = std::abs(dx) + std::abs(dy);
  const int volume = -30 * manhattan;
  PanVolume out;
  if (volume < -9999) {
    out.play = false;
    out.left = 0;
    out.right = 0;
    return out;
  }
  int pan = ((dx - dy) / 2) * 100;
  if (pan > 10000) {
    pan = 10000;
  }
  if (pan < -10000) {
    pan = -10000;
  }
  const double loud = FromCentiDb(volume);
  const double side = FromCentiDb(-std::abs(pan));
  out.left = loud * (pan > 0 ? side : 1.0);
  out.right = loud * (pan < 0 ? side : 1.0);
  return out;
}

std::string LoadSoundBank(const std::string& data_root, Mixer& mixer) {
  if (data_root.empty()) {
    return {};
  }
  ResolvedPath path = ResolveDataFile(data_root, "BEATDOWN.DAT");
  if (!path.error.empty()) {
    path = ResolveDataFile(data_root, "res/BEATDOWN.DAT");
  }
  if (!path.error.empty()) {
    Log("sfx: BEATDOWN.DAT was not found");
    return {};
  }
  const FileBytes file = ReadFileBytes(path.path);
  if (!file.error.empty()) {
    Log("sfx: " + file.error);
    return {};
  }
  const Result<Container> container = ParseContainer(file.bytes.data(), file.bytes.size());
  if (!container) {
    Log("sfx: " + container.error);
    return {};
  }
  int loaded = 0;
  for (const Row& row : kRows) {
    const Result<ByteSpan> bytes = ContainerEntryBytes(container.value, file.bytes.data(), file.bytes.size(),
                                                       static_cast<uint32_t>(row.entry));
    if (!bytes) {
      Log("sfx: entry " + std::to_string(row.entry) + " " + bytes.error);
      continue;
    }
    PcmBuffer pcm;
    const std::string wav = ReadWav(bytes.value.data, bytes.value.size, pcm);
    if (!wav.empty()) {
      Log("sfx: entry " + std::to_string(row.entry) + " " + wav);
      continue;
    }
    mixer.BindSfx(row.id, std::move(pcm), row.copies);
    ++loaded;
  }
  Log("sfx: loaded " + std::to_string(loaded) + " sounds");
  return {};
}

}  // namespace bd
