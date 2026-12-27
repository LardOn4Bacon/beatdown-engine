#pragma once

#include "engine/color.hpp"
#include "engine/cti.hpp"
#include "engine/framebuffer.hpp"
#include "engine/mapfile.hpp"
#include "engine/sfx.hpp"
#include "engine/skirmish.hpp"
#include "engine/units.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bd {

// Player orders. Movement follows docs/rules/pathing.md. Step time and the
// idle pause follow docs/rules/units.md. Owner 0 is the single-player gang
// (docs/formats/map-objects.md, docs/rules/ai.md).

inline constexpr int kPlayerOwner = 0;
inline constexpr int kControlGroups = 2;

// docs/rules/pathing.md sections 2 and 3.
inline constexpr int kStraightCost = 2;
inline constexpr int kDiagonalCost = 4;
inline constexpr int kSearchLimit = 500;
inline constexpr int kPathCap = 800;
inline constexpr int kPlayerWaitMs = 2000;
inline constexpr int kOtherWaitMs = 3000;
inline constexpr int kOrderGapMs = 500;
inline constexpr int kFormationPx = 133;
inline constexpr uint16_t kSolidFlags = 0x39;

// Path marks are a screen overlay so a headless shot can show the route.
// The rules do not name a path graphic.
inline constexpr Color kPathColor{64, 196, 255, 255};

// Fixed sim step. The script clock already advances 16 ms per frame, and
// units.md says a fixed-rate engine takes the first tick after each period.
// 16 ms is above 15 fps, so projectile hits use the cell under the new position.
inline constexpr int kSimTickMs = 16;
// The C runtime seed is not in the spec. Scripted runs share this seed.
// provisional.
inline constexpr uint32_t kSimSeed = 1;

// docs/rules/combat.md
inline constexpr int kRangedClosePx = 231;
inline constexpr int kMeleeClosePx = 53;
inline constexpr int kBulletPx = 350;
inline constexpr int kBulletMs = 600;
inline constexpr int kBombPx = 310;
inline constexpr int kBombMs = 1200;
inline constexpr int kFlamePx = 90;
inline constexpr int kFlameMs = 580;
inline constexpr int kShotRangePx = 350;
inline constexpr int kIllinatorPx = 310;
inline constexpr int kAllyPx = 198;
inline constexpr int kUnderAttackMs = 500;
inline constexpr int kPuffUpdates = 8;
inline constexpr int kFireUpdates = 18;
inline constexpr int kBombSpinMs = 80;
inline constexpr int kFlameAnimMs = 28;
inline constexpr int kSplashStepMs = 40;
// The arc byte table at 0x432520 is not in the docs.
// provisional: a triangle peaking at this many pixels.
inline constexpr int kFireBombArcPeak = 24;

// combat.md section 2.4. A new order sets the counter to 1. Each standing
// pass that is out of range or sight adds 1. If the counter was already
// above 10, that pass drops the order: 10 re-paths, then the 11th fails.
inline constexpr int kGangRepathMax = 10;
inline constexpr int kCopChaseGiveUp = 9;
inline constexpr int kCopFightGiveUp = 15;
inline constexpr int kCopFarPx = 528;
inline constexpr int kCopClosePx = 66;
inline constexpr int kCopSearchMs = 4000;
inline constexpr int kCrimeMugMs = 22000;
inline constexpr int kCrimeHitMs = 28000;
inline constexpr int kCrimeCandyMs = 12000;
// docs/rules/ai.md: shipped maps use +0x26 = 4 for the john behaviour entry.
inline constexpr int kJohnBehavior = 4;

// docs/rules/economy.md. "about 17 s" and "about 15 s" are not exact.
// provisional.
inline constexpr int kHookerBusyMs = 17000;
inline constexpr int kJohnBusyMs = 15000;
inline constexpr int kHookerRestMs = 23000;
inline constexpr int kNeutralRegenMs = 15000;
inline constexpr int kCopRegenMs = 5000;
inline constexpr int kMugPx = 56;
inline constexpr int kPayPx = 66;
inline constexpr int kDonPx = 297;
inline constexpr int kMarkerSteps = 16;

// docs/rules/economy.md, docs/rules/ai.md, docs/rules/m1-notes.md.
// Single-player mission start sets the computer-run flag on gangs 1-4.
// Gang 0 is the local player and is never computer-run. Multiplayer does not
// set the flag (docs/formats/cpg.md).
inline constexpr int kComputerOwnerLo = 1;
inline constexpr int kComputerOwnerHi = 4;

inline constexpr Color kShotBullet{255, 240, 80, 255};
inline constexpr Color kShotBomb{255, 120, 20, 255};
inline constexpr Color kShotFlame{255, 60, 20, 255};
inline constexpr Color kShotFire{180, 40, 10, 255};
inline constexpr Color kHudInk{255, 255, 255, 255};
inline constexpr Color kHudBack{0, 0, 0, 255};

struct FightBenchStats {
  int ticks = 0;
  int ai = 0;
  double ms = 0;
};

struct GridCell {
  int x = 0;
  int y = 0;
};

struct Route {
  bool reached = false;
  std::vector<GridCell> cells;
};

struct PathBenchStats {
  int units = 0;
  int reached = 0;
  double ms = 0;
};

// 8 directions, 0 = +x (down-right), clockwise. docs/formats/map-objects.md.
int FacingForStep(int dx, int dy);

// Both bits of `mask` are set. Edge masks include 0x01, so a bare 0x10 or 0x08
// does not count. docs/rules/pathing.md section 1.
bool HasMoveBits(uint16_t flags, uint16_t mask);

// Reused by Playfield::Search so a skirmish seek does not allocate the open
// list on every hunt. FindRoute still works with a null scratch.
struct RouteScratch {
  struct Node {
    int f = 0;
    int g = 0;
    int index = 0;
  };
  std::vector<int> parent;
  std::vector<int> best;
  std::vector<char> closed;
  std::vector<Node> open;
  std::vector<uint8_t> occ;
};

// 8-way A* from docs/rules/pathing.md. `occupied` is optional (1 = a unit).
// The searcher's own cell must not be marked occupied.
Route FindRoute(int width, int height, const uint16_t* flags, const uint8_t* occupied, int sx, int sy, int gx,
                int gy, RouteScratch* scratch = nullptr);

void DrawPathMarks(Framebuffer& fb, int camera_x, int camera_y, const std::vector<GridCell>& cells);

// docs/rules/pathing.md section 6. Wait is max(0, pause - rand), rand in 0..32767.
int IdleGap(int pause_ms, int rand_value);
// VC++5 C runtime LCG. pathing.md names rand() and the 0..32767 range.
uint32_t NextRand(uint32_t seed, int& value);

class Playfield {
 public:
  // rival_ai is single-player mission start: gangs 1-4 are computer-run.
  // Multiplayer maps (docs/formats/cpg.md, mp*.map) pass false.
  void Reset(const MissionMap& map, const Tileset& tiles, const UnitTiming& timing, bool rival_ai = true);
  // docs/rules/skirmish-setup.md sections 3 and 5, after Reset has copied the
  // records. Unoccupied gangs are freed. Computer opponents are the deviation
  // in docs/engine/skirmish-ai.md and are off unless setup.deviation is set.
  void BeginSkirmish(const SkirmishSetup& setup);
  void Tick(int64_t dt_ms);

  void Click(int world_x, int world_y, bool add);
  void Box(int x0, int y0, int x1, int y1, bool add);
  void Deselect();
  // Select these slot ids and nothing else. Does not move the camera.
  void SelectIds(const std::vector<int>& slots);
  int Cycle(int dir);
  void Group(int which, bool assign);
  bool Order(int cell_x, int cell_y, bool queue);
  void Stop();
  // One attack cycle per order, aimed at the target's cell at this moment.
  // docs/rules/combat.md section 2. The cell is not tracked after this call.
  bool Attack(int target_slot);
  // Test-only. Sets hp to 0 and credits the death, then the usual death check
  // runs on the next tick. Not a player order.
  bool DebugKill(int slot);
  int HitAny(int world_x, int world_y) const;

  bool Recruit(int type);
  bool Mug(int victim);
  bool BuyAmmo();
  // 0 NOPAIN, 1 CRAZZ, 2 HEAL V, 3 HEAL X.
  bool BuyCandy(int which);
  bool GiveCash(int receiver);

  void SetDebugEvery(int ticks);
  void SetSeed(uint32_t seed);
  void SetSfx(SfxFn fn, void* user);
  void LogState() const;
  std::string DebugLine(int slot) const;

  bool selected(int slot) const;
  int selected_count() const;
  int cell_x(int slot) const;
  int cell_y(int slot) const;
  int world_x(int slot) const;
  int world_y(int slot) const;
  int facing(int slot) const;
  int state(int slot) const;
  int frame_of(int slot) const;
  // True when the slot was loaded from the map. Stays true after the death fade
  // (state 0xFE) so a kill target still counts. docs/formats/map-objects.md.
  bool slot_seen(int slot) const;
  int hp(int slot) const;
  int max_hp(int slot) const;
  int cash(int slot) const;
  int ammo(int slot) const;
  int order_of(int slot) const;
  int owner(int slot) const;
  int unit_type(int slot) const;
  int score(int gang) const;
  int alive(int gang) const;
  int bombs() const { return bombs_; }
  int computer_gangs() const;
  // Gang block +0x2c. True for gangs 1-4 after a single-player mission start.
  bool computer_run(int gang) const;
  bool skirmish_active() const { return skirmish_; }
  const std::string& skirmish_log() const { return skirmish_log_; }
  const std::string& skirmish_decisions() const { return variance_.decisions(); }
  uint64_t skirmish_decision_hash() const { return variance_.decision_hash(); }
  uint32_t seed() const { return rng_; }
  int64_t now() const { return now_; }
  bool running(int slot) const;
  int step_ms(int slot) const;
  bool idle(int slot) const;
  bool waiting(int slot) const;
  std::vector<GridCell> route(int slot) const;
  std::vector<GridCell> marks() const;
  std::vector<UnitPose> Poses() const;
  void DrawShots(Framebuffer& fb, int camera_x, int camera_y) const;
  void DrawHud(Framebuffer& fb) const;
  int group_index() const { return group_index_; }
  const std::string& note() const { return note_; }
  const UnitTiming& timing() const { return timing_; }

 private:
  struct Actor {
    bool used = false;
    bool player = false;
    int world_x = 0;
    int world_y = 0;
    int facing = 0;
    int frame = 0;
    int state = 0;
    int type = 0;
    int owner = 0;
    int hp = 0;
    int max_hp = 0;
    int ammo = 0;
    int atk_bonus = 0;
    int def_bonus = 0;
    int cash = 0;
    int cash_cap = 0;
    int order = 0;
    int behavior = 0;
    int target = -1;
    int target_x = 0;
    int target_y = 0;
    // Player melee order that is still walking up. -1 when there is none.
    // A diagonal neighbour is in range (Chebyshev 1). combat.md section 6.
    int closing = -1;
    bool attacking = false;
    bool running = false;
    bool selected = false;
    std::vector<GridCell> path;
    bool stepping = false;
    bool waiting = false;
    int from_x = 0;
    int from_y = 0;
    int to_x = 0;
    int to_y = 0;
    int into_x = 0;
    int into_y = 0;
    int64_t step_start = 0;
    int step_ms = 0;
    int64_t wait_start = 0;
    int64_t last_frame = 0;
    int64_t idle_timer = 0;
    int64_t last_think = 0;
    int64_t route_timer = 0;
    int64_t regen_stamp = 0;
    int64_t cuff_until = 0;
    int64_t busy_until = 0;
    int64_t death_stamp = 0;
    int path_tries = 0;
    // Target hp when this chase last looked. A drop means a hit landed.
    int chase_hp = -1;
    int wp_count = 0;
    int wp_index = 0;
    int wp_mode = 0;
    int wp_dir = 1;
    int home_cell = 0;
    std::array<int, 10> wp{};
    std::array<int, 10> wp_wait{};
    bool splash = false;
    int splash_frame = 0;
    int64_t splash_stamp = 0;
    bool cash_marker = false;
    int marker_frame = 0;
    int64_t marker_stamp = 0;
    int candy = 0;
    int candy_ms = 220;
    int fade = 0;
    bool seen = false;
  };

  struct Gang {
    int kills[4]{};
    int cops = 0;
    int pedestrians = 0;
    int hookers = 0;
    int looted = 0;
    int mugged = 0;
    int pimp = 0;
    int ever = 0;
    int alive = 0;
    int computer = 0;
    int under = 0;
    int64_t under_until = 0;
    int won = 0;
  };

  struct Shot {
    int kind = 0;
    int owner = 0;
    int shooter = -1;
    int atk = 0;
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    int x = 0;
    int y = 0;
    int64_t t0 = 0;
    int64_t t1 = 1;
    int updates = 0;
    int frame = 0;
    int64_t frame_stamp = 0;
    bool live = true;
  };

  struct Room {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    uint8_t kind = 0;
  };

  bool Selectable(const Actor& actor) const;
  int CellZ(int world_x, int world_y) const;
  bool Inside(const Actor& actor, int x, int y) const;
  int HitSlot(int world_x, int world_y) const;
  uint16_t FlagsAt(int x, int y) const;
  bool Occupied(int x, int y, int self) const;
  bool Reserved(int x, int y, int self) const;
  bool Taken(int x, int y, int self) const;
  void FillOccupied(std::vector<uint8_t>& occ, int self) const;
  Route Search(int self, int sx, int sy, int gx, int gy) const;
  mutable RouteScratch search_scratch_{};
  bool AllowStep(int cx, int cy, int nx, int ny) const;
  int StepDuration(const Actor& actor) const;
  int Rand();
  void Halt(Actor& actor);
  void TryBegin(int slot);
  void HandleWait(int slot);
  void Resolve(int slot);
  void AdvanceAnim(Actor& actor);
  bool Issue(Actor& actor, int slot, int cell_x, int cell_y, bool queue, bool group);

  const Actor* At(int slot) const;
  bool Alive(const Actor& actor) const;
  bool GangMember(int slot) const;
  int CentreX(int cell) const;
  int CentreY(int cell) const;
  bool SightBlocked(int x0, int y0, int x1, int y1) const;
  bool SightAt(int px, int py) const;
  bool MeleeWall(int cx, int cy, int nx, int ny) const;
  // Straight-line distance. "Within N px" in ai.md and combat.md (350, 310, 198).
  bool WithinPx(const Actor& a, const Actor& b, int px) const;
  int Euclid2(int x0, int y0, int x1, int y1) const;
  void FaceCell(Actor& actor, int cell_x, int cell_y);
  void FacedCell(const Actor& actor, int& x, int& y) const;
  bool MeleeReach(const Actor& actor, int cell_x, int cell_y) const;
  // combat.md section 6. Empty target cell, or the free neighbour nearest the
  // attacker (0x4203d0). False when the cell is occupied and no neighbour is free.
  bool MeleeApproach(const Actor& actor, int tx, int ty, int& dest_x, int& dest_y) const;
  bool CanStrike(const Actor& actor, const Actor& target) const;
  void FinishClosing(int slot);
  bool BeginAttack(int slot, int target, bool hold);
  void AttackThink(int slot);
  void ActFrame(int slot, int frame);
  void CancelAttack(Actor& actor);
  void SpawnShot(int slot, int kind, int length, int flight_ms);
  void AdvanceShots();
  void WalkShot(Shot& shot, int x0, int y0, int x1, int y1, bool stop);
  void HitCell(Shot& shot, int cx, int cy, bool stop, bool& hit);
  void ApplyHit(int victim, int attacker, int damage);
  void CreditKill(int killer, int victim);
  void React(int victim, int attacker);
  void ReportCrime(int criminal, int victim, int code);
  int NearestCop(int x, int y, int exclude) const;
  void Cuff(int slot, int ms);
  bool PathToward(int slot, int cell_x, int cell_y);
  void CloseIn(int slot);
  void GangAI(int slot);
  // Skirmish-only. No order and no 350 px target: walk toward an enemy.
  // docs/engine/skirmish-ai.md. Campaign gangs do not call it.
  void SeekEnemy(int slot);
  // True only for a skirmish computer gang. Campaign gangs leave this false.
  bool VarianceUnit(int slot) const;
  void FlushVariance();
  void CopAI(int slot);
  void NeutralAI(int slot);
  void FollowRoute(int slot);
  void DeathCheck(int slot);
  void Timers(int slot);
  void Regen(int slot, bool cop);
  int UnitInCell(int x, int y, int ignore) const;
  bool InRoomKind(int x, int y, int kind) const;
  void ShowCash(Actor& actor);
  int Pay(Actor& from, Actor& to, int amount);
  int SelectedLeader() const;
  void Cue(SfxId id, bool positional, int tile_x, int tile_y);

  UnitTiming timing_{};
  int width_ = 0;
  int height_ = 0;
  std::vector<uint16_t> flags_;
  std::vector<uint16_t> sight_;
  std::vector<uint8_t> z_;
  std::vector<Actor> actors_;
  std::array<Gang, 5> gangs_{};
  std::vector<Shot> shots_;
  std::vector<Room> rooms_;
  int bombs_ = 0;
  int debug_every_ = 0;
  int tick_index_ = 0;
  int64_t last_dt_ = kSimTickMs;
  int64_t cop_search_ = 0;
  bool cop_searched_ = false;
  std::vector<int> groups_[kControlGroups];
  int group_index_ = 0;
  int64_t now_ = 0;
  // units.md / audio-video.md: mode 10 ammo clerk, mode 12 chemist.
  int cursor_mode_ = 0;
  int shop_toggles_ = 0;
  int64_t last_order_ms_ = 0;
  int last_order_x_ = -1;
  int last_order_y_ = -1;
  bool have_order_ = false;
  uint32_t rng_ = 1;
  bool skirmish_ = false;
  SkirmishAiVariance variance_{};
  std::string skirmish_log_;
  size_t skirmish_logged_ = 0;
  std::string note_;
  SfxFn sfx_fn_ = nullptr;
  void* sfx_user_ = nullptr;
};

PathBenchStats BenchPaths(const MissionMap& map, const Tileset& tiles, int units);

} // namespace bd
