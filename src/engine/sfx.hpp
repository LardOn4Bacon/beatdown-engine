#pragma once

namespace bd {

// Sounds named in docs/rules. The container format for the samples is the
// PCM WAV entries in BEATDOWN.DAT (docs/formats/sprite-container.md). Which
// index is which sound is not in the specs. See the TODO in sfx.cpp.

enum class SfxId : int {
  Click = 0,      // units.md / combat.md: empty gun, local player
  Swing,          // combat.md: melee frame 2
  HitQueen,       // combat.md: melee hit, attacker type 2
  HitMelee,       // combat.md: melee hit, attacker types 7 and 8
  Explosion,      // combat.md: fire bomb lands
  DeathFemale,    // units.md: types 2, 5, 13, 14
  DeathOther,     // units.md: every other type
  Whistle,        // ai.md: cop takes the crime
  Cash,           // economy.md: hooker hands cash to The Don
  Count
};

using SfxFn = void (*)(void* user, SfxId id);

const char* SfxName(SfxId id);

// Logged once. No sample is bound until a spec names the WAV index.
void LogSoundBankGap();

}  // namespace bd
