#pragma once

#include "engine/color.hpp"
#include "engine/cti.hpp"
#include "engine/framebuffer.hpp"
#include "engine/mapfile.hpp"
#include "engine/units.hpp"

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

// 8-way A* from docs/rules/pathing.md. `occupied` is optional (1 = a unit).
// The searcher's own cell must not be marked occupied.
Route FindRoute(int width, int height, const uint16_t* flags, const uint8_t* occupied, int sx, int sy, int gx,
                int gy);

void DrawPathMarks(Framebuffer& fb, int camera_x, int camera_y, const std::vector<GridCell>& cells);

// docs/rules/pathing.md section 6. Wait is max(0, pause - rand), rand in 0..32767.
int IdleGap(int pause_ms, int rand_value);
// VC++5 C runtime LCG. pathing.md names rand() and the 0..32767 range.
uint32_t NextRand(uint32_t seed, int& value);

class Playfield {
 public:
  void Reset(const MissionMap& map, const Tileset& tiles, const UnitTiming& timing);
  void Tick(int64_t dt_ms);

  void Click(int world_x, int world_y, bool add);
  void Box(int x0, int y0, int x1, int y1, bool add);
  void Deselect();
  int Cycle(int dir);
  void Group(int which, bool assign);
  bool Order(int cell_x, int cell_y, bool queue);
  void Stop();

  bool selected(int slot) const;
  int selected_count() const;
  int cell_x(int slot) const;
  int cell_y(int slot) const;
  int world_x(int slot) const;
  int world_y(int slot) const;
  int facing(int slot) const;
  int state(int slot) const;
  bool running(int slot) const;
  int step_ms(int slot) const;
  bool idle(int slot) const;
  bool waiting(int slot) const;
  std::vector<GridCell> route(int slot) const;
  std::vector<GridCell> marks() const;
  std::vector<UnitPose> Poses() const;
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
    int hp = 0;
    int order = 0;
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
  bool AllowStep(int cx, int cy, int nx, int ny) const;
  int StepDuration(const Actor& actor) const;
  int Rand();
  void Halt(Actor& actor);
  void TryBegin(int slot);
  void HandleWait(int slot);
  void Resolve(int slot);
  void AdvanceAnim(Actor& actor);
  bool Issue(Actor& actor, int slot, int cell_x, int cell_y, bool queue, bool group);

  UnitTiming timing_{};
  int width_ = 0;
  int height_ = 0;
  std::vector<uint16_t> flags_;
  std::vector<uint8_t> z_;
  std::vector<Actor> actors_;
  std::vector<int> groups_[kControlGroups];
  int group_index_ = 0;
  int64_t now_ = 0;
  int64_t last_order_ms_ = 0;
  int last_order_x_ = -1;
  int last_order_y_ = -1;
  bool have_order_ = false;
  uint32_t rng_ = 1;
  std::string note_;
};

PathBenchStats BenchPaths(const MissionMap& map, const Tileset& tiles, int units);

} // namespace bd
