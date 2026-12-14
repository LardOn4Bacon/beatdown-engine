#include "engine/skirmish.hpp"

#include "engine/datadir.hpp"
#include "engine/play.hpp"

#include <algorithm>

namespace bd {
namespace {

bool SlotUsed(const MissionMap& map, int slot) {
  if (slot < 0 || slot >= static_cast<int>(map.units.size())) {
    return false;
  }
  return map.units[static_cast<size_t>(slot)].used;
}

bool GangHasUnits(const MissionMap& map, int gang) {
  if (gang < 0 || gang >= kSkirmishGangs) {
    return false;
  }
  const int begin = gang * kSkirmishGangSlots;
  for (int slot = begin; slot < begin + kSkirmishGangSlots; ++slot) {
    if (SlotUsed(map, slot)) {
      return true;
    }
  }
  return false;
}

// docs/rules/skirmish-setup.md section 3 (0x41b4b0): state 0xFE is unused.
// Member counters are filled from used records afterwards, so a freed gang
// stays at ever = 0 and alive = 0. Shipped mp maps have the eliminate flag
// on, which is when the exe itself zeros those counters.
void FreeGang(MissionMap& map, int gang) {
  const int begin = gang * kSkirmishGangSlots;
  for (int slot = begin; slot < begin + kSkirmishGangSlots; ++slot) {
    if (slot < 0 || slot >= static_cast<int>(map.units.size())) {
      break;
    }
    MapUnit& unit = map.units[static_cast<size_t>(slot)];
    unit.used = false;
    unit.state = 0xFE;
    unit.hp = 0;
  }
}

int ClampLevel(int level) {
  if (level < kSkirmishVarianceSteady) {
    return kSkirmishVarianceSteady;
  }
  if (level > kSkirmishVarianceWild) {
    return kSkirmishVarianceWild;
  }
  return level;
}

} // namespace

int CountRivalGangs(const MissionMap& map) {
  int count = 0;
  for (int gang = 1; gang < kSkirmishGangs; ++gang) {
    if (GangHasUnits(map, gang)) {
      ++count;
    }
  }
  return count;
}

int RivalGangsInFile(const std::string& root, const std::string& relative) {
  if (root.empty() || relative.empty()) {
    return -1;
  }
  const ResolvedPath file = ResolveDataFile(root, relative);
  if (!file.error.empty()) {
    return -1;
  }
  const FileBytes bytes = ReadFileBytes(file.path);
  if (!bytes.error.empty() || bytes.bytes.empty()) {
    return -1;
  }
  const Result<MissionMap> map = ParseMap(bytes.bytes.data(), bytes.bytes.size());
  if (!map) {
    return -1;
  }
  return CountRivalGangs(map.value);
}

SkirmishSetup PrepareSkirmishMap(MissionMap& map, int requested) {
  SkirmishSetup setup;
  setup.map_rivals = CountRivalGangs(map);
  // Default: every rival block the map already filled. A 4-gang map keeps 3.
  int want = requested < 0 ? setup.map_rivals : requested;
  if (want < 0) {
    want = 0;
  }
  if (want > 3) {
    want = 3;
  }
  setup.requested = want;
  // Single-device: the local player is gang 0 (red), the host slot.
  // docs/rules/skirmish-setup.md section 2. That gang is not freed.
  setup.occupied[0] = true;
  int kept = 0;
  for (int gang = 1; gang < kSkirmishGangs; ++gang) {
    const bool has = GangHasUnits(map, gang);
    // Deviation: a requested opponent occupies the slot instead of deleting it.
    // docs/engine/skirmish-ai.md. The original frees every gang with no human.
    if (has && kept < want) {
      setup.occupied[gang] = true;
      ++kept;
    } else {
      setup.occupied[gang] = false;
      FreeGang(map, gang);
    }
  }
  setup.kept = kept;
  // 1 human + each computer opponent. 0 opponents is session < 2 (section 4 step 5).
  setup.session_players = 1 + kept;

  // docs/rules/skirmish-setup.md section 4: must-kill is rewritten when eliminate is on.
  // 0 for the local gang, 1 for every other occupied gang, 0 for an empty gang.
  // No team byte is written. Section 4: there are no alliances.
  if (map.settings[0x00] == 1) {
    for (int gang = 0; gang < kSkirmishGangs; ++gang) {
      const uint8_t bit = (gang != 0 && setup.occupied[gang]) ? 1 : 0;
      map.settings[static_cast<size_t>(0x02 + gang)] = bit;
    }
  }
  return setup;
}

SkirmishAiVariance::SkirmishAiVariance(uint32_t session_seed, int level) : rng_(session_seed), level_(ClampLevel(level)) {
  // Spread shrinks on steady so a gang stays near the campaign's even temper,
  // and opens up on wild. Drawn once, in gang order, from this stream only.
  const int lo = level_ == kSkirmishVarianceSteady ? 35 : (level_ == kSkirmishVarianceMed ? 10 : 0);
  const int hi = level_ == kSkirmishVarianceSteady ? 65 : (level_ == kSkirmishVarianceMed ? 90 : 100);
  const int span = hi - lo + 1;
  for (int gang = 0; gang < kSkirmishGangs; ++gang) {
    personality_[gang] = lo + Draw(span);
  }
}

int SkirmishAiVariance::personality(int gang) const { return Weight(gang); }

int SkirmishAiVariance::Weight(int gang) const {
  if (gang < 0 || gang >= kSkirmishGangs) {
    return 50;
  }
  return personality_[gang];
}

int SkirmishAiVariance::Draw(int n) {
  if (n <= 1) {
    return 0;
  }
  int value = 0;
  rng_ = NextRand(rng_, value);
  return value % n;
}

int SkirmishAiVariance::Jitter(int gang, int span, bool aggressive_shorter) {
  if (span <= 0) {
    return 0;
  }
  int raw = Draw(span + 1);
  const int weight = Weight(gang);
  if (aggressive_shorter) {
    raw = raw * (100 - weight) / 100;
  } else {
    raw = raw * (40 + (100 - weight)) / 100;
  }
  if (raw < 0) {
    raw = 0;
  }
  return raw;
}

int SkirmishAiVariance::IdleJitter(int gang) {
  const int span = level_ == kSkirmishVarianceSteady ? 400 : (level_ == kSkirmishVarianceMed ? 1200 : 2800);
  return Jitter(gang, span, false);
}

int SkirmishAiVariance::AttackJitter(int gang) {
  const int span = level_ == kSkirmishVarianceSteady ? 200 : (level_ == kSkirmishVarianceMed ? 700 : 1600);
  return Jitter(gang, span, true);
}

int SkirmishAiVariance::RegroupJitter(int gang) {
  const int span = level_ == kSkirmishVarianceSteady ? 200 : (level_ == kSkirmishVarianceMed ? 700 : 1600);
  return Jitter(gang, span, true);
}

int SkirmishAiVariance::Repick(int gang, const std::vector<int>& valid, const std::vector<int>& dist2, int first) {
  if (valid.size() < 2 || dist2.size() != valid.size()) {
    return first;
  }
  const int chance = level_ == kSkirmishVarianceSteady ? 15 : (level_ == kSkirmishVarianceMed ? 40 : 70);
  if (Draw(100) >= chance) {
    return first;
  }
  std::vector<int> order(valid.size());
  for (int i = 0; i < static_cast<int>(order.size()); ++i) {
    order[static_cast<size_t>(i)] = i;
  }
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
    if (dist2[static_cast<size_t>(a)] != dist2[static_cast<size_t>(b)]) {
      return dist2[static_cast<size_t>(a)] < dist2[static_cast<size_t>(b)];
    }
    return valid[static_cast<size_t>(a)] < valid[static_cast<size_t>(b)];
  });
  const int n = static_cast<int>(order.size());
  int pick = Draw(n);
  const int other = Draw(n);
  // Aggressive weight keeps the nearer of two rolls. Defensive keeps the farther.
  if (Weight(gang) >= 50) {
    pick = std::min(pick, other);
  } else {
    pick = std::max(pick, other);
  }
  return valid[static_cast<size_t>(order[static_cast<size_t>(pick)])];
}

} // namespace bd
