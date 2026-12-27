#include "engine/skirmish.hpp"

#include "engine/campaign.hpp"
#include "engine/play.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

namespace bd {
namespace {

bool LivingRecord(const MapUnit& unit) { return unit.used && unit.hp > 0 && unit.state < 0x16; }

int ClampPredict(int predict) {
  if (predict < static_cast<int>(SkirmishPredict::Steady)) {
    return static_cast<int>(SkirmishPredict::Steady);
  }
  if (predict > static_cast<int>(SkirmishPredict::Wild)) {
    return static_cast<int>(SkirmishPredict::Wild);
  }
  return predict;
}

const char* PersonalityName(int weight) { return weight >= 50 ? "aggressive" : "defensive"; }

} // namespace

const char* SkirmishPredictName(int predict) {
  switch (ClampPredict(predict)) {
    case static_cast<int>(SkirmishPredict::Steady):
      return "STEADY";
    case static_cast<int>(SkirmishPredict::Wild):
      return "WILD";
    default:
      return "MIXED";
  }
}

int ClampSkirmishDifficulty(int difficulty) {
  if (difficulty < static_cast<int>(SkirmishDifficulty::Easy)) {
    return static_cast<int>(SkirmishDifficulty::Easy);
  }
  if (difficulty > static_cast<int>(SkirmishDifficulty::Hard)) {
    return static_cast<int>(SkirmishDifficulty::Hard);
  }
  return difficulty;
}

const char* SkirmishDifficultyName(int difficulty) {
  switch (ClampSkirmishDifficulty(difficulty)) {
    case static_cast<int>(SkirmishDifficulty::Easy):
      return "EASY";
    case static_cast<int>(SkirmishDifficulty::Hard):
      return "HARD";
    default:
      return "NORMAL";
  }
}

uint32_t SkirmishSeedFromClock() {
  const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
  uint32_t seed = static_cast<uint32_t>(ticks) ^ static_cast<uint32_t>(static_cast<uint64_t>(ticks) >> 32);
  if (seed == 0) {
    seed = 1;
  }
  return seed;
}

int SkirmishGangMembers(const MissionMap& map, int gang) {
  // docs/rules/skirmish-setup.md section 2. Gang 4 is slots 128-215.
  int begin = 0;
  int end = 0;
  if (gang >= 0 && gang < kSkirmishGangs) {
    begin = gang * kSkirmishGangSlots;
    end = begin + kSkirmishGangSlots;
  } else if (gang == kNeutralGang) {
    begin = 128;
    end = kMapUnits;
  } else {
    return 0;
  }
  int count = 0;
  const int slots = static_cast<int>(map.units.size());
  for (int i = begin; i < end && i < slots; ++i) {
    if (LivingRecord(map.units[static_cast<size_t>(i)])) {
      ++count;
    }
  }
  return count;
}

int SkirmishOpponentSlots(const MissionMap& map) {
  int count = 0;
  for (int gang = 1; gang < kSkirmishGangs; ++gang) {
    if (SkirmishGangMembers(map, gang) > 0) {
      ++count;
    }
  }
  return count;
}

SkirmishSetup PlanSkirmish(const MissionMap& map, const SkirmishRequest& request) {
  SkirmishSetup out;
  out.active = true;
  out.seed = request.seed;
  out.rng = request.seed;
  out.predict = ClampPredict(request.predict);
  out.difficulty = ClampSkirmishDifficulty(request.difficulty);
  out.ai_player = request.ai_player;
  for (int gang = 0; gang < kSkirmishGangs; ++gang) {
    out.personality[gang] = -1;
    out.personality_roll[gang] = -1;
  }

  // docs/rules/skirmish-setup.md section 3. The eliminate flag gates the
  // counter zeroing and the must-kill rewrite. Freeing itself always runs.
  const MissionObjectives objectives = ReadObjectives(map.settings);
  out.eliminate = objectives.eliminate;
  out.rewrite_must_kill = objectives.eliminate;
  out.zero_counters = objectives.eliminate;

  const bool present[kSkirmishGangs] = {SkirmishGangMembers(map, 0) > 0, SkirmishGangMembers(map, 1) > 0,
                                        SkirmishGangMembers(map, 2) > 0, SkirmishGangMembers(map, 3) > 0};

  // Section 2: the local player is gang 0 (red), join slot 0, the host.
  // Single-device play has one human, so gang 0 stays and the other gangs are
  // the ones section 3 would delete.
  out.occupied[0] = true;
  int want = request.opponents;
  if (want < 0) {
    want = 0;
    for (int gang = 1; gang < kSkirmishGangs; ++gang) {
      if (present[gang]) {
        ++want;
      }
    }
  }
  if (want > 3) {
    want = 3;
  }
  out.requested = want;

  // Deviation (docs/engine/skirmish-ai.md): want > 0 keeps the lowest occupied
  // opponent slots and marks them computer-run instead of freeing them.
  // want == 0 follows section 3 and deletes every gang with no human.
  int kept = 0;
  for (int gang = 1; gang < kSkirmishGangs && kept < want; ++gang) {
    if (!present[gang]) {
      continue;
    }
    out.occupied[gang] = true;
    ++kept;
  }
  out.opponents = kept;

  // Section 5: 0x41b310 sets gang 4 only. Gangs 0-3 stay clear on the spec path.
  out.computer[kNeutralGang] = true;
  if (kept > 0) {
    out.deviation = true;
    for (int gang = 1; gang < kSkirmishGangs; ++gang) {
      if (out.occupied[gang]) {
        out.computer[gang] = true;
      }
    }
  }
  if (request.ai_player) {
    // Test hook. The player gang is still gang 0 for the win/loss check.
    out.deviation = true;
    out.computer[0] = true;
  }

  // Section 4. Must-kill is rewritten when eliminate is on: 0 for the local
  // gang, 1 for every other occupied gang, 0 for an empty slot. No alliances.
  int sides = 0;
  for (int gang = 0; gang < kSkirmishGangs; ++gang) {
    const bool side = gang == 0 || out.occupied[gang];
    if (side) {
      ++sides;
    }
    if (out.rewrite_must_kill) {
      if (gang == 0) {
        out.must_kill[gang] = 0;
      } else {
        out.must_kill[gang] = out.occupied[gang] ? 1 : 0;
      }
    }
  }
  out.sides = sides;

  // Personalities are drawn once, before the first tick, from the session seed.
  // The campaign idle-pause generator is a different stream and is not used here.
  if (out.deviation) {
    for (int gang = 0; gang < kSkirmishGangs; ++gang) {
      if (!out.computer[gang]) {
        continue;
      }
      int roll = 0;
      out.rng = NextRand(out.rng, roll);
      out.personality_roll[gang] = roll;
      out.personality[gang] = roll % 101;
    }
  }

  std::ostringstream log;
  log << "skirmish setup opponents=" << out.opponents << " requested=" << out.requested << " sides=" << out.sides
      << " must-kill=" << static_cast<int>(out.must_kill[0]) << static_cast<int>(out.must_kill[1])
      << static_cast<int>(out.must_kill[2]) << static_cast<int>(out.must_kill[3])
      << " eliminate=" << (out.eliminate ? 1 : 0) << " seed=" << out.seed << " predict=" << SkirmishPredictName(out.predict)
      << " difficulty=" << SkirmishDifficultyName(out.difficulty)
      << " ai-player=" << (out.ai_player ? 1 : 0) << " deviation=" << (out.deviation ? 1 : 0)
      << " neutral-ai=" << (out.computer[kNeutralGang] ? 1 : 0);
  for (int gang = 0; gang < kSkirmishGangs; ++gang) {
    const int begin = gang * kSkirmishGangSlots;
    if (!out.occupied[gang]) {
      if (present[gang]) {
        log << "\nskirmish gang=" << gang << " deleted slots=" << begin << "-" << (begin + kSkirmishGangSlots - 1);
      }
      continue;
    }
    int members = 0;
    int cash = 0;
    int hp = 0;
    int ammo = 0;
    bool have = false;
    const int slots = static_cast<int>(map.units.size());
    for (int i = begin; i < begin + kSkirmishGangSlots && i < slots; ++i) {
      const MapUnit& unit = map.units[static_cast<size_t>(i)];
      if (!LivingRecord(unit)) {
        continue;
      }
      ++members;
      cash += unit.cash;
      if (!have) {
        hp = unit.hp;
        ammo = unit.ammo;
        have = true;
      }
    }
    // Section 3: money, units, hp and ammo are the map records. Nothing scales them.
    log << "\nskirmish gang=" << gang << " members=" << members << " cash=" << cash << " hp=" << hp << " ammo=" << ammo
        << " computer=" << (out.computer[gang] ? 1 : 0);
  }
  if (out.deviation) {
    log << "\nskirmish deviation computer-opponents docs/engine/skirmish-ai.md";
    for (int gang = 0; gang < kSkirmishGangs; ++gang) {
      if (out.personality[gang] < 0) {
        continue;
      }
      log << "\nskirmish-ai gang=" << gang << " personality=" << PersonalityName(out.personality[gang])
          << " weight=" << out.personality[gang] << " roll=" << out.personality_roll[gang];
    }
  } else {
    log << "\nskirmish spec opponents=0 sides=" << out.sides;
  }
  out.log = log.str();
  return out;
}

void SkirmishAiVariance::Clear() {
  active_ = false;
  predict_ = static_cast<int>(SkirmishPredict::Mixed);
  difficulty_ = static_cast<int>(SkirmishDifficulty::Normal);
  grace_ms_ = 0;
  grace_noted_ = false;
  rng_ = 1;
  personality_.fill(-1);
  slots_ = {};
  decisions_.clear();
}

void SkirmishAiVariance::Arm(const SkirmishSetup& setup) {
  Clear();
  bool any = false;
  for (int gang = 0; gang < kSkirmishGangs; ++gang) {
    personality_[static_cast<size_t>(gang)] = setup.personality[gang];
    if (setup.computer[gang]) {
      any = true;
    }
  }
  if (!setup.deviation || !any) {
    return;
  }
  active_ = true;
  predict_ = ClampPredict(setup.predict);
  difficulty_ = ClampSkirmishDifficulty(setup.difficulty);
  grace_ms_ = 0;
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
    grace_ms_ = 12000;
  } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
    grace_ms_ = 28000;
  }
  rng_ = setup.rng;
}

uint64_t SkirmishAiVariance::decision_hash() const {
  // FNV-1a 64. Same decision text, same hash.
  uint64_t hash = 14695981039346656037ull;
  for (unsigned char ch : decisions_) {
    hash ^= ch;
    hash *= 1099511628211ull;
  }
  return hash;
}

int SkirmishAiVariance::Rand() {
  int value = 0;
  rng_ = NextRand(rng_, value);
  return value;
}

int SkirmishAiVariance::Weight(int gang) const {
  if (gang < 0 || gang >= kSkirmishGangs) {
    return 50;
  }
  const int weight = personality_[static_cast<size_t>(gang)];
  return weight < 0 ? 50 : weight;
}

void SkirmishAiVariance::Note(const std::string& line) {
  decisions_ += line;
  decisions_ += '\n';
}

int SkirmishAiVariance::IdleExtra(int slot, int gang, int waypoint) {
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return 0;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  if (row.idle_extra_wp == waypoint) {
    return row.idle_extra;
  }
  const int roll = Rand();
  const int weight = Weight(gang);
  const int scale = predict_ + 1;
  // Defensive gangs add a longer pause on top of the record wait (ai.md section 3).
  const int band = scale * (16 + (100 - weight));
  int extra = band <= 0 ? 0 : roll % (band + 1);
  // Hard returns the roll unchanged. A softer difficulty waits longer on the same roll.
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
    extra *= 2;
  } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
    extra *= 3;
  }
  row.idle_extra_wp = waypoint;
  row.idle_extra = extra;
  Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) + " decide=idle extra=" +
       std::to_string(extra) + " weight=" + std::to_string(weight) + " wp=" + std::to_string(waypoint));
  return extra;
}

bool SkirmishAiVariance::IdleGate(int slot, int gang, int64_t now_ms) {
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return false;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  if (!row.idle_set) {
    const int roll = Rand();
    const int weight = Weight(gang);
    const int scale = predict_ + 1;
    const int band = scale * (8 + (100 - weight) / 2);
    int extra = band <= 0 ? 0 : roll % (band + 1);
    if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
      extra *= 2;
    } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
      extra *= 3;
    }
    row.idle_set = true;
    row.idle_until = now_ms + extra;
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
         " decide=idle-gate ms=" + std::to_string(extra) + " weight=" + std::to_string(weight));
  }
  return now_ms < row.idle_until;
}

bool SkirmishAiVariance::RepickNow(int slot, int gang) {
  if (!active_) {
    return false;
  }
  const int roll = Rand() % 100;
  const int scale = predict_ + 1;
  const int weight = Weight(gang);
  // Aggressive gangs switch targets more often. Steady keeps this rare.
  int chance = scale * 8 + (weight - 50) / 10;
  if (chance < 4) {
    chance = 4;
  }
  if (chance > 70) {
    chance = 70;
  }
  const bool take = roll < chance;
  Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
       " decide=repick-check roll=" + std::to_string(roll) + " chance=" + std::to_string(chance) +
       " take=" + (take ? "1" : "0") + " weight=" + std::to_string(weight));
  return take;
}

int SkirmishAiVariance::Choose(int count, int gang) {
  if (count <= 1) {
    return 0;
  }
  const int roll = Rand();
  const int weight = Weight(gang);
  // Aggressive weight prefers the campaign's first slot. Defensive weight
  // prefers a later valid slot. The candidate list is still ai.md's scan.
  if (weight >= 50) {
    if ((roll % 100) < weight) {
      return 0;
    }
    return roll % count;
  }
  if ((roll % 100) < (100 - weight)) {
    return count - 1;
  }
  return roll % count;
}

void SkirmishAiVariance::NoteRepick(int slot, int gang, int from_slot, int to_slot) {
  Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) + " decide=repick from=" +
       std::to_string(from_slot) + " to=" + std::to_string(to_slot) + " weight=" + std::to_string(Weight(gang)));
}

bool SkirmishAiVariance::Delay(int slot, int gang, int64_t now_ms, bool attack) {
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return false;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  if (now_ms < row.hold_until) {
    return true;
  }
  if (row.delay_armed) {
    return false;
  }
  row.delay_armed = true;
  const int roll = Rand();
  const int weight = Weight(gang);
  const int scale = predict_ + 1;
  const int base = attack ? (100 - weight) : (70 - weight / 2);
  int ms = scale * (base > 0 ? base : 0) / 8;
  ms += roll % (24 * scale + 1);
  // One sim step is 16 ms. A shorter roll does not move the action.
  if (ms < 16) {
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) + " decide=delay " +
         (attack ? "attack" : "regroup") + " ms=0 weight=" + std::to_string(weight));
    return false;
  }
  if (ms > 480) {
    ms = 480;
  }
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
    ms *= 2;
    if (ms > 960) {
      ms = 960;
    }
  } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
    ms *= 3;
    if (ms > 1600) {
      ms = 1600;
    }
  }
  row.hold_until = now_ms + ms;
  Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) + " decide=delay " +
       (attack ? "attack" : "regroup") + " ms=" + std::to_string(ms) + " weight=" + std::to_string(weight));
  return true;
}

bool SkirmishAiVariance::Holding(int slot, int64_t now_ms) const {
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return false;
  }
  return now_ms < slots_[static_cast<size_t>(slot)].hold_until;
}

void SkirmishAiVariance::Release(int slot) {
  if (slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  row.idle_set = false;
  row.idle_until = 0;
  row.idle_extra_wp = -2;
  row.delay_armed = false;
  row.hold_until = 0;
  // The opening hold stays. A fight that ends on the start cell must not
  // restart it, and a member who has already left does not walk home to wait.
  // The next seek can idle and regroup once more. docs/engine/skirmish-ai.md.
  row.seek_idled = false;
  row.seek_regrouped = false;
  row.seek_next = 0;
  row.seek_home = false;
  row.home_noted = false;
}

bool SkirmishAiVariance::SeekDue(int slot, int64_t now_ms, bool enemy_close, bool numbers_dropped) const {
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return false;
  }
  const SlotVar& row = slots_[static_cast<size_t>(slot)];
  if (now_ms >= row.seek_next) {
    return true;
  }
  // A home guard wakes when an enemy reaches the aggro radius. Hard never sets
  // seek_home, so this clause does not change a hard decision.
  if (row.seek_home && enemy_close) {
    return true;
  }
  // A defensive hold ends early when an enemy closes in or the gang loses someone.
  return (enemy_close || numbers_dropped) && row.seek_hold_set && row.seek_next == row.seek_hold_until &&
         now_ms < row.seek_hold_until;
}

bool SkirmishAiVariance::NearStart(int slot, int cell_x, int cell_y) {
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return false;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  if (!row.start_set) {
    row.start_set = true;
    row.start_x = cell_x;
    row.start_y = cell_y;
  }
  const int dx = cell_x - row.start_x;
  const int dy = cell_y - row.start_y;
  // Three cells. Still "near the start" for the defensive hold.
  return dx * dx + dy * dy <= 9;
}

bool SkirmishAiVariance::FinishDue(int64_t now_ms) const {
  if (!active_) {
    return false;
  }
  // Easy opening hold can last 52 s, and the seed-21 mpfar easy match ends
  // near 56 s. These clocks sit after that, and after the 8000-tick hard pin.
  int due = 160000;
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
    due = 48000;
  } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
    due = 64000;
  }
  return now_ms >= due;
}

int SkirmishAiVariance::SeekCadence() const {
  // Steady re-checks often and directly. Wild waits longer between re-paths.
  int ms = 512 + predict_ * 384;
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
    ms *= 2;
  } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
    ms *= 3;
  }
  return ms;
}

int SkirmishAiVariance::SeekHoldMs(int gang) {
  const int weight = Weight(gang);
  const int scale = predict_ + 1;
  int base = 0;
  if (weight >= 50) {
    // Aggressive. Weight 100 waits 0. Weight 50 waits 400 ms on steady, 1200 on wild.
    base = (100 - weight) * 8 * scale;
  } else {
    // Defensive. Weight 0 waits 4800 ms on steady and is capped at 8000 on wild.
    base = (100 - weight) * 48 * scale;
  }
  const int roll = Rand() % (120 * scale + 1);
  int ms = base + roll;
  if (weight >= 50 && ms > 900 * scale) {
    ms = 900 * scale;
  }
  if (ms > 8000) {
    ms = 8000;
  }
  // Flat opening delay on top of the hard hold. Hard adds nothing, so its ms
  // and the roll that produced it stay the pre-change values. The flat gap
  // between normal and easy is larger than a short match, so a softer setting
  // cannot finish first just because a later roll picked a shorter fight.
  if (difficulty_ != static_cast<int>(SkirmishDifficulty::Hard) && grace_ms_ > 0) {
    const int mul = difficulty_ == static_cast<int>(SkirmishDifficulty::Easy) ? 3 : 2;
    const int cap = difficulty_ == static_cast<int>(SkirmishDifficulty::Easy) ? 52000 : 28000;
    ms = ms * mul + grace_ms_;
    if (ms > cap) {
      ms = cap;
    }
    if (!grace_noted_) {
      grace_noted_ = true;
      Note("skirmish-ai decide=grace ms=" + std::to_string(grace_ms_) + " difficulty=" +
           SkirmishDifficultyName(difficulty_));
    }
  }
  return ms;
}

SkirmishAiVariance::SeekPlan SkirmishAiVariance::PlanSeek(int slot, int gang, int64_t now_ms, bool near_start,
                                                         bool enemy_close, bool numbers_dropped, int candidates,
                                                         bool can_regroup, int own_alive, int max_enemy) {
  SeekPlan plan;
  if (!active_ || slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return plan;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  const int weight = Weight(gang);
  const bool finish = FinishDue(now_ms);
  // Hard never sets this. Clearing it does not draw a number.
  row.seek_home = false;
  if (!row.seek_hold_set) {
    row.seek_hold_set = true;
    int ms = 0;
    // Only a gang still on its start cell, with no one close and no losses, holds.
    if (near_start && !enemy_close && !numbers_dropped) {
      ms = SeekHoldMs(gang);
    }
    row.seek_hold_until = now_ms + ms;
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
         " decide=seek-hold ms=" + std::to_string(ms) + " weight=" + std::to_string(weight));
    if (ms >= 16) {
      row.seek_next = row.seek_hold_until;
      return plan;
    }
  } else if (near_start && !enemy_close && !numbers_dropped && now_ms < row.seek_hold_until) {
    row.seek_next = row.seek_hold_until;
    return plan;
  }

  // Steady does not roll an idle, a regroup, or a re-pick. It walks at the nearest enemy.
  if (!row.seek_idled && predict_ > static_cast<int>(SkirmishPredict::Steady)) {
    row.seek_idled = true;
    const int roll = Rand() % 100;
    int chance = predict_ == static_cast<int>(SkirmishPredict::Mixed) ? 30 : 62;
    if (weight < 50) {
      chance += 15;
    }
    if (chance > 90) {
      chance = 90;
    }
    int ms = 0;
    if (roll < chance) {
      const int band = (predict_ + 1) * (weight < 50 ? 480 : 160);
      ms = Rand() % (band + 1);
      if (ms > 1800) {
        ms = 1800;
      }
      if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
        ms *= 2;
        if (ms > 3600) {
          ms = 3600;
        }
      } else if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
        ms *= 3;
        if (ms > 5400) {
          ms = 5400;
        }
      }
    }
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
         " decide=seek-idle roll=" + std::to_string(roll) + " chance=" + std::to_string(chance) +
         " ms=" + std::to_string(ms) + " weight=" + std::to_string(weight));
    if (ms >= 16 && !finish) {
      row.seek_next = now_ms + ms;
      return plan;
    }
  }

  if (can_regroup && !row.seek_regrouped && predict_ > static_cast<int>(SkirmishPredict::Steady)) {
    const int roll = Rand() % 100;
    int chance = predict_ == static_cast<int>(SkirmishPredict::Mixed) ? 10 : 34;
    if (weight >= 60) {
      chance /= 2;
    }
    if (weight < 40) {
      chance += 8;
    }
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
         " decide=seek-regroup-check roll=" + std::to_string(roll) + " chance=" + std::to_string(chance) +
         " weight=" + std::to_string(weight));
    if (roll < chance && !finish) {
      row.seek_regrouped = true;
      row.seek_next = now_ms + SeekCadence();
      plan.act = SeekPlan::Act::Regroup;
      return plan;
    }
    if (roll < chance) {
      row.seek_regrouped = true;
    }
  }

  plan.act = SeekPlan::Act::Hunt;
  plan.enemy_index = 0;
  if (candidates > 1 && predict_ > static_cast<int>(SkirmishPredict::Steady)) {
    const int roll = Rand() % 100;
    int chance = predict_ == static_cast<int>(SkirmishPredict::Mixed) ? 16 : 40;
    if (weight < 50) {
      chance += 10;
    }
    if (weight >= 75) {
      chance -= 8;
    }
    if (chance < 0) {
      chance = 0;
    }
    if (roll < chance) {
      int span = predict_ == static_cast<int>(SkirmishPredict::Wild) && candidates > 2 ? 3 : 2;
      if (span > candidates) {
        span = candidates;
      }
      plan.enemy_index = span <= 2 ? 1 : 1 + (Rand() % (span - 1));
    }
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
         " decide=seek-repick-check roll=" + std::to_string(roll) + " chance=" + std::to_string(chance) +
         " index=" + std::to_string(plan.enemy_index) + " weight=" + std::to_string(weight));
  }
  // The repick roll above is the hard one. Outnumbered softer gangs then
  // regroup instead of hunting, until an enemy is inside the aggro radius.
  // After the finish clock that retreat never ends a match whose other gang
  // is standing still, so the same rolls run and the member hunts.
  if (!finish && difficulty_ != static_cast<int>(SkirmishDifficulty::Hard) && !enemy_close && own_alive > 0 &&
      max_enemy > 0) {
    const bool retreat = difficulty_ == static_cast<int>(SkirmishDifficulty::Easy) ? max_enemy > own_alive
                                                                                    : max_enemy >= own_alive * 2;
    if (retreat) {
      Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
           " decide=seek-retreat own=" + std::to_string(own_alive) + " enemy=" + std::to_string(max_enemy) +
           " difficulty=" + SkirmishDifficultyName(difficulty_));
      row.seek_next = now_ms + SeekCadence();
      plan.act = SeekPlan::Act::Regroup;
      plan.enemy_index = 0;
      return plan;
    }
  }
  if (finish) {
    plan.act = SeekPlan::Act::Hunt;
    plan.enemy_index = 0;
    if (!row.finish_noted) {
      row.finish_noted = true;
      Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
           " decide=seek-finish difficulty=" + SkirmishDifficultyName(difficulty_));
    }
  }
  row.seek_next = now_ms + SeekCadence();
  return plan;
}

void SkirmishAiVariance::NoteSeek(int slot, int gang, const std::string& rest) {
  Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) + " " + rest);
}

void SkirmishAiVariance::SeekAgain(int slot, int64_t when_ms) {
  if (slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return;
  }
  slots_[static_cast<size_t>(slot)].seek_next = when_ms;
}

int SkirmishAiVariance::AggroPx() const {
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Easy)) {
    return 160;
  }
  if (difficulty_ == static_cast<int>(SkirmishDifficulty::Normal)) {
    return 280;
  }
  return kSeekClosePx;
}

bool SkirmishAiVariance::Committed(int index, int alive, int64_t now_ms) const {
  if (FinishDue(now_ms) || difficulty_ == static_cast<int>(SkirmishDifficulty::Hard) || alive <= 1 || index < 0 ||
      index >= alive) {
    return true;
  }
  const int limit = difficulty_ == static_cast<int>(SkirmishDifficulty::Easy) ? std::max(1, (alive + 2) / 3)
                                                                              : std::max(1, (alive + 1) / 2);
  const int wave = difficulty_ == static_cast<int>(SkirmishDifficulty::Easy) ? 12000 : 8000;
  const int shift = static_cast<int>((now_ms / wave) % alive);
  const int pos = (index + shift) % alive;
  return pos < limit;
}

void SkirmishAiVariance::HoldHome(int slot, int gang, int64_t now_ms) {
  if (slot < 0 || slot >= static_cast<int>(slots_.size())) {
    return;
  }
  SlotVar& row = slots_[static_cast<size_t>(slot)];
  const int wait = SeekCadence();
  row.seek_home = true;
  row.seek_next = now_ms + wait;
  if (!row.home_noted) {
    row.home_noted = true;
    Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) +
         " decide=seek-home ms=" + std::to_string(wait) + " difficulty=" + SkirmishDifficultyName(difficulty_));
  }
}

bool SkirmishAiVariance::TakeAssist(int slot, int gang) {
  if (!active_ || difficulty_ == static_cast<int>(SkirmishDifficulty::Hard)) {
    return true;
  }
  // Slot index only. No roll, so this does not move the session stream.
  // Normal keeps about two thirds. Easy keeps about one fifth.
  const bool take = difficulty_ == static_cast<int>(SkirmishDifficulty::Easy) ? (slot % 5) == 0 : (slot % 3) != 0;
  Note("skirmish-ai slot=" + std::to_string(slot) + " gang=" + std::to_string(gang) + " decide=assist take=" +
       (take ? "1" : "0") + " difficulty=" + SkirmishDifficultyName(difficulty_));
  return take;
}

bool SkirmishAiVariance::AvoidWeakest() const {
  return active_ && difficulty_ != static_cast<int>(SkirmishDifficulty::Hard);
}

} // namespace bd
