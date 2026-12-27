#pragma once

#include "engine/mapfile.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace bd {

// docs/rules/skirmish-setup.md section 2. Record slots are fixed:
// 0-31 gang 0, 32-63 gang 1, 64-95 gang 2, 96-127 gang 3, 128-215 gang 4.
inline constexpr int kSkirmishGangSlots = 32;
inline constexpr int kSkirmishGangs = 4;
inline constexpr int kNeutralGang = 4;

// Menu and --skirmish-predict. Higher is less like the campaign gang AI.
// docs/engine/skirmish-ai.md. Not an original lobby option.
enum class SkirmishPredict { Steady = 0, Mixed = 1, Wild = 2 };

// Engine difficulty for computer gangs. Hard is the behaviour from before this
// setting existed. Normal is the default. docs/engine/skirmish-ai.md.
enum class SkirmishDifficulty { Easy = 0, Normal = 1, Hard = 2 };

// Defensive gangs hold near their start until an enemy is this close.
// It is outside the 350 px scan, so the hold ends by walking, and the scan
// takes over once that range is reached. docs/engine/skirmish-ai.md.
// Hard uses this radius. Normal and easy use a smaller one (AggroPx).
inline constexpr int kSeekClosePx = 420;

const char* SkirmishPredictName(int predict);
const char* SkirmishDifficultyName(int difficulty);
int ClampSkirmishDifficulty(int difficulty);

// -1 opponents means every opponent slot the map occupies (gangs 1-3).
// 0 is the spec path: delete every gang with no human. Fewer than 2 sides
// ends the match (docs/rules/skirmish-setup.md section 4 step 5).
// 1-3 keeps that many opponent gangs, lowest slot first, and deletes the rest.
struct SkirmishRequest {
  int opponents = -1;
  int predict = static_cast<int>(SkirmishPredict::Mixed);
  int difficulty = static_cast<int>(SkirmishDifficulty::Normal);
  bool ai_player = false;
  uint32_t seed = 1;
};

// Clock when --seed is omitted. Logged so the run can be repeated with --seed.
uint32_t SkirmishSeedFromClock();

struct SkirmishSetup {
  bool active = false;
  // True when computer gangs replace deleted humans. docs/engine/skirmish-ai.md.
  bool deviation = false;
  bool eliminate = false;
  bool rewrite_must_kill = false;
  bool zero_counters = false;
  bool ai_player = false;
  bool occupied[kSkirmishGangs]{};
  bool computer[5]{};
  uint8_t must_kill[kSkirmishGangs]{};
  int sides = 0;
  int opponents = 0;
  int requested = 0;
  int predict = static_cast<int>(SkirmishPredict::Mixed);
  int difficulty = static_cast<int>(SkirmishDifficulty::Normal);
  // -1 when that gang is not computer-run. Otherwise 0..100, higher is aggressive.
  int personality[kSkirmishGangs]{};
  int personality_roll[kSkirmishGangs]{};
  uint32_t seed = 1;
  // LCG state after the personality draws. The match stream continues from here.
  uint32_t rng = 1;
  std::string log;
};

// Living records in that gang's slot block. Section 2, not the owner byte.
int SkirmishGangMembers(const MissionMap& map, int gang);
int SkirmishOpponentSlots(const MissionMap& map);

// docs/rules/skirmish-setup.md sections 3, 4 and 5, plus the deviation.
SkirmishSetup PlanSkirmish(const MissionMap& map, const SkirmishRequest& request);

// Non-original. Layered on docs/rules/ai.md section 3. Does nothing unless Arm
// is called, and Arm is only called for a skirmish that has a computer gang.
// Campaign ticks never enter these methods, so they do not draw random numbers
// and do not change the campaign idle-pause generator.
class SkirmishAiVariance {
 public:
  void Clear();
  void Arm(const SkirmishSetup& setup);
  bool active() const { return active_; }
  const std::string& decisions() const { return decisions_; }
  uint64_t decision_hash() const;

  // Extra route wait, rolled once per visit. Defensive weights wait longer.
  int IdleExtra(int slot, int gang, int waypoint);
  // True while this idle stint's opening pause has not elapsed.
  bool IdleGate(int slot, int gang, int64_t now_ms);
  // Occasional re-pick. False keeps ai.md's first valid slot.
  bool RepickNow(int slot, int gang);
  int Choose(int count, int gang);
  void NoteRepick(int slot, int gang, int from_slot, int to_slot);
  // Seek is the skirmish-only step in docs/engine/skirmish-ai.md. It runs when
  // the 350 px scan found nobody and the member has no route. Campaign ticks
  // never call these.
  bool SeekDue(int slot, int64_t now_ms, bool enemy_close, bool numbers_dropped) const;
  bool NearStart(int slot, int cell_x, int cell_y);
  struct SeekPlan {
    enum class Act { Wait, Regroup, Hunt } act = Act::Wait;
    // Index into the nearest-first enemy list. 0 is the nearest.
    int enemy_index = 0;
  };
  SeekPlan PlanSeek(int slot, int gang, int64_t now_ms, bool near_start, bool enemy_close, bool numbers_dropped,
                    int candidates, bool can_regroup, int own_alive, int max_enemy);
  void NoteSeek(int slot, int gang, const std::string& rest);
  // A path that did not start. Look again sooner than the hunt cadence.
  void SeekAgain(int slot, int64_t when_ms);
  // Hard is 420. Softer difficulties wake a hold from closer in.
  int AggroPx() const;
  // Hard commits every member. Softer difficulties keep some at home.
  bool Committed(int index, int alive, int64_t now_ms) const;
  void HoldHome(int slot, int gang, int64_t now_ms);
  // Hard always joins a mate's target and does not roll. Softer difficulties often refuse.
  bool TakeAssist(int slot, int gang);
  // Hard keeps the repick. Softer difficulties will not switch onto the weakest unit.
  bool AvoidWeakest() const;
  // Late-match finishing pressure. docs/engine/skirmish-ai.md. Hard stays on
  // the pre-change path until this clock, so an 8000-tick pin does not move.
  bool FinishDue(int64_t now_ms) const;
  // Jitter before an attack cycle or a regroup path. Combat ranges are not touched.
  bool Delay(int slot, int gang, int64_t now_ms, bool attack);
  bool Holding(int slot, int64_t now_ms) const;
  // Next idle stint and the next engagement may roll again.
  void Release(int slot);

 private:
  struct SlotVar {
    int idle_extra_wp = -2;
    int idle_extra = 0;
    int64_t idle_until = 0;
    bool idle_set = false;
    int64_t hold_until = 0;
    bool delay_armed = false;
    bool start_set = false;
    int start_x = 0;
    int start_y = 0;
    bool seek_hold_set = false;
    int64_t seek_hold_until = 0;
    int64_t seek_next = 0;
    bool seek_regrouped = false;
    bool seek_idled = false;
    bool seek_home = false;
    bool home_noted = false;
    bool finish_noted = false;
  };

  int Rand();
  int Weight(int gang) const;
  int SeekHoldMs(int gang);
  int SeekCadence() const;
  void Note(const std::string& line);

  bool active_ = false;
  int predict_ = 1;
  int difficulty_ = static_cast<int>(SkirmishDifficulty::Normal);
  int grace_ms_ = 0;
  bool grace_noted_ = false;
  uint32_t rng_ = 1;
  std::array<int, kSkirmishGangs> personality_{};
  std::array<SlotVar, 128> slots_{};
  std::string decisions_;
};

} // namespace bd
