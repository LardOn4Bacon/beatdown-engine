#pragma once

#include <string>

namespace bd {

class Mixer;

// docs/rules/audio-video.md. Entry numbers are BEATDOWN.DAT container indexes.
// Entry 24 is a WAV the exe never loads, so it is not an event.

enum class SfxId : int {
  Gunshot = 0,  // 38, classes 1 and 2
  Burst,        // 39, class 3, once per burst
  HeavyShot,    // 41, class 4
  Flame,        // 36, class 6, once when the burst starts
  Whoosh,       // 46, melee step 2 and the fire-bomb throw
  HitMelee,     // 40, attacker types 7 and 8
  HitQueen,     // 42, attacker type 2
  Explosion,    // 35
  DeathOther,   // 34
  DeathFemale,  // 33, types 2, 5, 13, 14
  Click,        // 32, empty gun, local player, flat
  Cash,         // 31
  Whistle,      // 48
  UnderAttack,  // 22, flat, first frame the local gang is hit
  Recruit,      // 58, flat
  GiveCash,     // 47, flat
  AmmoClick,    // 37, ammo purchase and the C key
  ShopOpen,     // 28, flat
  Nopain,       // 29
  Crazz,        // 25
  HealV,        // 26
  HealX,        // 27
  MenuHold,     // 30, the only looped sound
  MenuConfirm,  // 43
  MenuClick,    // 44
  Typing,       // 45
  Count
};

// positional, tile_x, tile_y. Flat play passes positional false.
using SfxFn = void (*)(void* user, SfxId id, bool positional, int tile_x, int tile_y);

struct PanVolume {
  bool play = true;
  double left = 1;
  double right = 1;
};

int SfxEntry(SfxId id);
int SfxCopies(SfxId id);
const char* SfxName(SfxId id);

// audio-video.md section 1.4. Camera origin is pixels. 640x480 centres x on
// cam/33 + 9. 800x600 uses + 12. y is not centred.
PanVolume PositionalPan(int tile_x, int tile_y, int cam_x_px, int cam_y_px, int base_w);
PanVolume FlatPan();

// Load every mapped entry from BEATDOWN.DAT. A missing file is not fatal.
std::string LoadSoundBank(const std::string& data_root, Mixer& mixer);

}  // namespace bd
