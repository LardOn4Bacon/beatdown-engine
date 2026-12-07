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

// Player orders. docs/rules/units.md for step time, docs/formats/cti.md for
// the blocked-cell flag, docs/formats/map-objects.md for facing and for owner
// 0 as the single-player gang. The search itself is not in those documents.

inline constexpr int kPlayerOwner = 0;
inline constexpr int kControlGroups = 2;
inline constexpr uint16_t kBlockedFlag = 0x21;
// cti.md: 0x02 and 0x12 are guesses, 0x08 and 0x10 are untraced. Not walls.
inline constexpr uint16_t kUnspeccedPassBits = 0x02 | 0x08 | 0x10 | 0x12;

// Drawn over the map so a headless shot can see the route. Not from the spec.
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

// True only when both bits of 0x21 are set. docs/formats/cti.md.
bool CellBlocked(uint16_t flags);

// 8 directions, 0 = +x (down-right), clockwise. docs/formats/map-objects.md.
int FacingForStep(int dx, int dy);

// A* on the cell grid, 8-way, one cost per step (diagonal and orthogonal take
// the same time, units.md). No corner cutting. Engine choice, not original.
Route FindRoute(int width, int height, const uint8_t* blocked, int sx, int sy, int gx, int gy);

void DrawPathMarks(Framebuffer& fb, int camera_x, int camera_y, const std::vector<GridCell>& cells);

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
  std::vector<GridCell> route(int slot) const;
  std::vector<GridCell> marks() const;
  std::vector<UnitPose> Poses() const;
  int group_index() const { return group_index_; }
  int unspecced_cells() const { return unspecced_cells_; }
  const std::string& note() const { return note_; }
  const UnitTiming& timing() const { return timing_; }

 private:
  struct Actor {
    bool used = false;
    bool player = false;
    int world_x = 0;
    int world_y = 0;
    int facing = 0;
    int state = 0;
    int type = 0;
    int hp = 0;
    bool running = false;
    bool selected = false;
    std::vector<GridCell> path;
    bool stepping = false;
    int from_x = 0;
    int from_y = 0;
    int to_x = 0;
    int to_y = 0;
    int64_t step_start = 0;
    int step_ms = 0;
  };

  bool Selectable(const Actor& actor) const;
  int CellZ(int world_x, int world_y) const;
  bool Inside(const Actor& actor, int x, int y) const;
  int HitSlot(int world_x, int world_y) const;
  void BeginStep(Actor& actor);
  void Advance(Actor& actor);
  int StepDuration(const Actor& actor) const;
  bool Passable(int x, int y) const;

  UnitTiming timing_{};
  int width_ = 0;
  int height_ = 0;
  std::vector<uint8_t> blocked_;
  std::vector<uint8_t> z_;
  std::vector<Actor> actors_;
  std::vector<int> groups_[kControlGroups];
  int group_index_ = 0;
  int unspecced_cells_ = 0;
  int64_t now_ = 0;
  std::string note_;
};

PathBenchStats BenchPaths(const MissionMap& map, const Tileset& tiles, int units);

} // namespace bd
