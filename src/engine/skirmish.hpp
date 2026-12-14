#pragma once

#include "engine/mapfile.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Single-device skirmish. The record layout and the win rule follow
// docs/rules/skirmish-setup.md. Computer opponents and SkirmishAiVariance
// are not original behaviour: docs/engine/skirmish-ai.md.

// docs/rules/skirmish-setup.md section 2. Slot >> 5 is the gang for 0-127.
// 128-215 are gang 4 (neutrals and cops) and are never freed.
inline constexpr int kSkirmishGangSlots = 32;
inline constexpr int kSkirmishGangs = 4;
inline constexpr int kSkirmishNeutralSlot = 128;

// Predictability of the non-original variance layer.
// 0 steady, 1 med, 2 wild. Higher is less like the campaign AI.
inline constexpr int kSkirmishVarianceSteady = 0;
inline constexpr int kSkirmishVarianceMed = 1;
inline constexpr int kSkirmishVarianceWild = 2;

inline const char* SkirmishVarianceName(int level) {
  if (level <= kSkirmishVarianceSteady) {
    return "steady";
  }
  if (level == kSkirmishVarianceMed) {
    return "med";
  }
  return "wild";
}

// Result of the 0x41b4b0 rewrites for one single-device match.
// `requested` is the menu or CLI count. `kept` is how many rival gangs
// still have units. `session_players` is 1 + kept: the local human plus
// each computer opponent standing in for a human. 0 opponents leaves
// session_players at 1, which is the "< 2 players" win in section 4.
struct SkirmishSetup {
  int requested = 0;
  int kept = 0;
  int map_rivals = 0;
  int session_players = 1;
  bool occupied[kSkirmishGangs]{};
};

// Gangs 1-3 that have a used record in their 32-slot block.
int CountRivalGangs(const MissionMap& map);

// Reads a map file. -1 when the file cannot be parsed.
int RivalGangsInFile(const std::string& root, const std::string& relative);

// docs/rules/skirmish-setup.md sections 3 and 4 (0x41b4b0).
// `requested` < 0 means every rival gang the map already has.
// Money, hp and ammo of a kept record are not rewritten.
// Unkept gangs 1-3 are freed (state 0xFE). Neutrals are not.
// When the eliminate flag is on, must-kill is rewritten: 0 for the local
// gang, 1 for each kept rival, 0 for a freed gang.
SkirmishSetup PrepareSkirmishMap(MissionMap& map, int requested);

// Non-original. Layered on ai.md section 3. Does not draw from Playfield's
// LCG, so the campaign idle pause (max(0, pause - rand 0..32767)) is not
// shifted. Both streams are fixed by the one session seed.
// docs/engine/skirmish-ai.md.
class SkirmishAiVariance {
 public:
  SkirmishAiVariance() = default;
  SkirmishAiVariance(uint32_t session_seed, int level);

  int level() const { return level_; }
  // 0 defensive .. 100 aggressive. Chosen once at construction.
  int personality(int gang) const;
  int IdleJitter(int gang);
  int AttackJitter(int gang);
  int RegroupJitter(int gang);
  // `first` is the ai.md scan-order target. `valid` are the other in-range
  // enemies in that same scan. Returns `first` when this roll does not re-pick.
  int Repick(int gang, const std::vector<int>& valid, const std::vector<int>& dist2, int first);

 private:
  int Draw(int n);
  int Weight(int gang) const;
  int Jitter(int gang, int span, bool aggressive_shorter);

  uint32_t rng_ = 1;
  int level_ = kSkirmishVarianceMed;
  int personality_[kSkirmishGangs]{};
};

} // namespace bd
