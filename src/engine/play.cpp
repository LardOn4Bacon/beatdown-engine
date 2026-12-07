#include "engine/play.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <queue>
#include <sstream>

namespace bd {
namespace {

int Lerp(int from, int to, int64_t elapsed, int duration) {
  if (duration <= 0 || elapsed >= duration) {
    return to;
  }
  if (elapsed <= 0) {
    return from;
  }
  return from + static_cast<int>((static_cast<int64_t>(to - from) * elapsed) / duration);
}

int Rank(int x, int y) { return (x + y) * (kMapGrid + 1) + x; }

} // namespace

bool CellBlocked(uint16_t flags) { return (flags & kBlockedFlag) == kBlockedFlag; }

int FacingForStep(int dx, int dy) {
  if (dx == 1 && dy == 0) return 0;
  if (dx == 1 && dy == 1) return 1;
  if (dx == 0 && dy == 1) return 2;
  if (dx == -1 && dy == 1) return 3;
  if (dx == -1 && dy == 0) return 4;
  if (dx == -1 && dy == -1) return 5;
  if (dx == 0 && dy == -1) return 6;
  if (dx == 1 && dy == -1) return 7;
  return 0;
}

Route FindRoute(int width, int height, const uint8_t* blocked, int sx, int sy, int gx, int gy) {
  Route route;
  if (width <= 0 || height <= 0 || blocked == nullptr) {
    return route;
  }
  if (sx < 0 || sy < 0 || gx < 0 || gy < 0 || sx >= width || sy >= height || gx >= width || gy >= height) {
    return route;
  }
  const int goal = gy * width + gx;
  if (blocked[goal] != 0) {
    return route;
  }
  const int start = sy * width + sx;
  if (start == goal) {
    route.reached = true;
    route.cells.push_back(GridCell{sx, sy});
    return route;
  }

  const int count = width * height;
  std::vector<int> parent(static_cast<size_t>(count), -1);
  std::vector<int> best(static_cast<size_t>(count), std::numeric_limits<int>::max());
  std::vector<char> closed(static_cast<size_t>(count), 0);
  struct Node {
    int f = 0;
    int index = 0;
    bool operator<(const Node& other) const {
      if (f != other.f) {
        return f > other.f;
      }
      return index > other.index;
    }
  };
  std::priority_queue<Node> open;
  best[static_cast<size_t>(start)] = 0;
  const int h0 = std::max(std::abs(gx - sx), std::abs(gy - sy));
  open.push(Node{h0, start});

  // Neighbour order matches facing 0..7.
  static constexpr int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
  static constexpr int kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

  auto passable = [&](int x, int y) {
    if (x < 0 || y < 0 || x >= width || y >= height) {
      return false;
    }
    return blocked[y * width + x] == 0;
  };

  while (!open.empty()) {
    const Node node = open.top();
    open.pop();
    if (closed[static_cast<size_t>(node.index)]) {
      continue;
    }
    closed[static_cast<size_t>(node.index)] = 1;
    if (node.index == goal) {
      int cursor = goal;
      while (cursor >= 0) {
        route.cells.push_back(GridCell{cursor % width, cursor / width});
        if (cursor == start) {
          break;
        }
        cursor = parent[static_cast<size_t>(cursor)];
      }
      std::reverse(route.cells.begin(), route.cells.end());
      route.reached = !route.cells.empty() && route.cells.front().x == sx && route.cells.front().y == sy;
      return route;
    }
    const int x = node.index % width;
    const int y = node.index / width;
    const int g = best[static_cast<size_t>(node.index)];
    for (int dir = 0; dir < 8; ++dir) {
      const int nx = x + kDx[dir];
      const int ny = y + kDy[dir];
      if (!passable(nx, ny)) {
        continue;
      }
      // Engine choice: a diagonal step needs both orthogonal neighbours open,
      // so a route cannot clip the corner of a blocked cell.
      if (kDx[dir] != 0 && kDy[dir] != 0 && (!passable(x + kDx[dir], y) || !passable(x, y + kDy[dir]))) {
        continue;
      }
      const int next = ny * width + nx;
      if (closed[static_cast<size_t>(next)]) {
        continue;
      }
      const int ng = g + 1;
      if (ng >= best[static_cast<size_t>(next)]) {
        continue;
      }
      best[static_cast<size_t>(next)] = ng;
      parent[static_cast<size_t>(next)] = node.index;
      const int nf = ng + std::max(std::abs(gx - nx), std::abs(gy - ny));
      open.push(Node{nf, next});
    }
  }
  return route;
}

void DrawPathMarks(Framebuffer& fb, int camera_x, int camera_y, const std::vector<GridCell>& cells) {
  for (const GridCell& cell : cells) {
    const int world_x = (cell.x - cell.y) * 32 + 32;
    const int world_y = (cell.x + cell.y) * 24 + 24;
    const int sx = world_x - camera_x;
    const int sy = world_y - camera_y;
    fb.FillRect(sx - 2, sy, 5, 1, kPathColor);
    fb.FillRect(sx, sy - 2, 1, 5, kPathColor);
  }
}

void Playfield::Reset(const MissionMap& map, const Tileset& tiles, const UnitTiming& timing) {
  timing_ = timing;
  width_ = map.width;
  height_ = map.height;
  if (width_ < 0) {
    width_ = 0;
  }
  if (height_ < 0) {
    height_ = 0;
  }
  blocked_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
  z_.assign(blocked_.size(), 0);
  unspecced_cells_ = 0;
  for (int y = 0; y < height_; ++y) {
    for (int x = 0; x < width_; ++x) {
      const int id = map.Cell(x, y);
      uint16_t flags = 0;
      uint8_t z = 0;
      if (id >= 0 && static_cast<size_t>(id) < tiles.defs.size()) {
        flags = tiles.defs[static_cast<size_t>(id)].flags;
        z = tiles.defs[static_cast<size_t>(id)].z;
      }
      const size_t at = static_cast<size_t>(y * width_ + x);
      blocked_[at] = CellBlocked(flags) ? 1 : 0;
      z_[at] = z;
      if ((flags & kUnspeccedPassBits) != 0) {
        ++unspecced_cells_;
      }
    }
  }
  actors_.assign(kMapUnits, {});
  for (int i = 0; i < static_cast<int>(map.units.size()) && i < kMapUnits; ++i) {
    const MapUnit& unit = map.units[static_cast<size_t>(i)];
    if (!unit.used) {
      continue;
    }
    Actor& actor = actors_[static_cast<size_t>(i)];
    actor.used = true;
    actor.player = unit.owner == kPlayerOwner && unit.hp > 0;
    actor.world_x = unit.x;
    actor.world_y = unit.y;
    actor.facing = unit.facing < 8 ? unit.facing : 0;
    actor.state = unit.state;
    actor.type = unit.type;
    actor.hp = unit.hp;
    actor.running = unit.running != 0;
    actor.selected = actor.player && unit.selected != 0 && unit.state < 0x16;
  }
  for (std::vector<int>& group : groups_) {
    group.clear();
  }
  group_index_ = 0;
  now_ = 0;
  std::ostringstream note;
  note << "path: A* 8-way, equal cost for a diagonal step, engine choice, not original. "
       << "blocked only when flags & 0x21 == 0x21. unspecced pass bits on " << unspecced_cells_
       << " cells stay passable.";
  note_ = note.str();
}

bool Playfield::Selectable(const Actor& actor) const {
  return actor.used && actor.player && actor.hp > 0 && actor.state < 0x16;
}

int Playfield::CellZ(int world_x, int world_y) const {
  if (world_x < 0 || world_y < 0 || width_ <= 0 || height_ <= 0) {
    return 0;
  }
  const int x = world_x / kUnitSubcell;
  const int y = world_y / kUnitSubcell;
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return 0;
  }
  return z_[static_cast<size_t>(y * width_ + x)];
}

bool Playfield::Inside(const Actor& actor, int x, int y) const {
  const UnitPlace place = PlaceUnit(actor.world_x, actor.world_y, CellZ(actor.world_x, actor.world_y));
  const int x0 = place.left + kSelectX0;
  const int y0 = place.top + kSelectY0;
  const int x1 = place.left + kSelectX1;
  const int y1 = place.top + kSelectY1;
  return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

int Playfield::HitSlot(int world_x, int world_y) const {
  int best = -1;
  int best_rank = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!Selectable(actor) || !Inside(actor, world_x, world_y)) {
      continue;
    }
    const int rank = Rank(actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
    if (rank >= best_rank) {
      best_rank = rank;
      best = i;
    }
  }
  return best;
}

void Playfield::Click(int world_x, int world_y, bool add) {
  const int slot = HitSlot(world_x, world_y);
  if (slot < 0) {
    if (!add) {
      Deselect();
    }
    return;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (add) {
    actor.selected = !actor.selected;
    return;
  }
  Deselect();
  actor.selected = true;
}

void Playfield::Box(int x0, int y0, int x1, int y1, bool add) {
  if (x0 > x1) {
    std::swap(x0, x1);
  }
  if (y0 > y1) {
    std::swap(y0, y1);
  }
  if (!add) {
    Deselect();
  }
  for (Actor& actor : actors_) {
    if (!Selectable(actor)) {
      continue;
    }
    const UnitPlace place = PlaceUnit(actor.world_x, actor.world_y, CellZ(actor.world_x, actor.world_y));
    const int ax0 = place.left + kSelectX0;
    const int ay0 = place.top + kSelectY0;
    const int ax1 = place.left + kSelectX1;
    const int ay1 = place.top + kSelectY1;
    if (ax0 <= x1 && x0 <= ax1 && ay0 <= y1 && y0 <= ay1) {
      actor.selected = true;
    }
  }
}

void Playfield::Deselect() {
  for (Actor& actor : actors_) {
    actor.selected = false;
  }
}

int Playfield::Cycle(int dir) {
  std::vector<int> slots;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (Selectable(actors_[static_cast<size_t>(i)])) {
      slots.push_back(i);
    }
  }
  if (slots.empty()) {
    return -1;
  }
  int at = -1;
  for (int i = 0; i < static_cast<int>(slots.size()); ++i) {
    if (actors_[static_cast<size_t>(slots[static_cast<size_t>(i)])].selected) {
      at = i;
    }
  }
  int next = 0;
  if (at < 0) {
    next = dir < 0 ? static_cast<int>(slots.size()) - 1 : 0;
  } else {
    const int count = static_cast<int>(slots.size());
    next = (at + (dir < 0 ? -1 : 1) + count) % count;
  }
  Deselect();
  const int slot = slots[static_cast<size_t>(next)];
  actors_[static_cast<size_t>(slot)].selected = true;
  return slot;
}

void Playfield::Group(int which, bool assign) {
  if (which < 0 || which >= kControlGroups) {
    return;
  }
  group_index_ = which;
  if (assign) {
    groups_[which].clear();
    for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
      if (actors_[static_cast<size_t>(i)].selected) {
        groups_[which].push_back(i);
      }
    }
    return;
  }
  if (groups_[which].empty()) {
    return;
  }
  Deselect();
  for (int slot : groups_[which]) {
    if (slot >= 0 && slot < static_cast<int>(actors_.size()) && Selectable(actors_[static_cast<size_t>(slot)])) {
      actors_[static_cast<size_t>(slot)].selected = true;
    }
  }
}

bool Playfield::Passable(int x, int y) const {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return false;
  }
  return blocked_[static_cast<size_t>(y * width_ + x)] == 0;
}

int Playfield::StepDuration(const Actor& actor) const {
  const UnitTimingRow& row = timing_.ForType(actor.type);
  int ms = actor.running ? row.run_step_ms : row.walk_step_ms;
  if (ms < 1) {
    ms = 1;
  }
  return ms;
}

void Playfield::BeginStep(Actor& actor) {
  while (!actor.path.empty()) {
    const GridCell next = actor.path.front();
    const int cx = actor.world_x / kUnitSubcell;
    const int cy = actor.world_y / kUnitSubcell;
    const int dx = next.x - cx;
    const int dy = next.y - cy;
    if (dx == 0 && dy == 0) {
      actor.path.erase(actor.path.begin());
      continue;
    }
    if (dx < -1 || dx > 1 || dy < -1 || dy > 1) {
      actor.path.clear();
      actor.stepping = false;
      if (actor.state == 1 || actor.state == 2) {
        actor.state = 0;
      }
      return;
    }
    actor.facing = FacingForStep(dx, dy);
    actor.from_x = actor.world_x;
    actor.from_y = actor.world_y;
    actor.to_x = actor.world_x + dx * kUnitSubcell;
    actor.to_y = actor.world_y + dy * kUnitSubcell;
    actor.step_ms = StepDuration(actor);
    actor.step_start = now_;
    actor.stepping = true;
    actor.state = 1;
    return;
  }
  actor.stepping = false;
  if (actor.state == 1 || actor.state == 2) {
    actor.state = 0;
  }
}

bool Playfield::Order(int cell_x, int cell_y, bool queue) {
  if (!Passable(cell_x, cell_y) || blocked_.empty()) {
    return false;
  }
  bool any = false;
  for (Actor& actor : actors_) {
    if (!actor.selected || !Selectable(actor)) {
      continue;
    }
    int from_x = actor.world_x / kUnitSubcell;
    int from_y = actor.world_y / kUnitSubcell;
    if (queue && !actor.path.empty()) {
      from_x = actor.path.back().x;
      from_y = actor.path.back().y;
    }
    const Route found = FindRoute(width_, height_, blocked_.data(), from_x, from_y, cell_x, cell_y);
    if (!found.reached || found.cells.empty()) {
      continue;
    }
    std::vector<GridCell> steps(found.cells.begin() + 1, found.cells.end());
    if (!queue || (actor.path.empty() && !actor.stepping)) {
      actor.path = std::move(steps);
      actor.stepping = false;
      BeginStep(actor);
    } else {
      actor.path.insert(actor.path.end(), steps.begin(), steps.end());
    }
    any = true;
  }
  return any;
}

void Playfield::Stop() {
  for (Actor& actor : actors_) {
    if (!actor.selected) {
      continue;
    }
    actor.path.clear();
    actor.stepping = false;
    if (actor.state == 1 || actor.state == 2) {
      actor.state = 0;
    }
  }
}

void Playfield::Advance(Actor& actor) {
  if (!actor.stepping && !actor.path.empty()) {
    BeginStep(actor);
  }
  while (actor.stepping && now_ - actor.step_start >= actor.step_ms) {
    actor.world_x = actor.to_x;
    actor.world_y = actor.to_y;
    if (!actor.path.empty()) {
      actor.path.erase(actor.path.begin());
    }
    actor.stepping = false;
    const int64_t end = actor.step_start + actor.step_ms;
    if (actor.path.empty()) {
      if (actor.state == 1 || actor.state == 2) {
        actor.state = 0;
      }
      break;
    }
    BeginStep(actor);
    if (actor.stepping) {
      actor.step_start = end;
    }
  }
  if (!actor.stepping) {
    return;
  }
  int64_t elapsed = now_ - actor.step_start;
  if (elapsed < 0) {
    elapsed = 0;
  }
  actor.world_x = Lerp(actor.from_x, actor.to_x, elapsed, actor.step_ms);
  actor.world_y = Lerp(actor.from_y, actor.to_y, elapsed, actor.step_ms);
  actor.state = 1;
}

void Playfield::Tick(int64_t dt_ms) {
  if (dt_ms < 0) {
    dt_ms = 0;
  }
  now_ += dt_ms;
  for (Actor& actor : actors_) {
    if (!actor.used || !actor.player) {
      continue;
    }
    Advance(actor);
  }
}

bool Playfield::selected(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return false;
  }
  return actors_[static_cast<size_t>(slot)].selected;
}

int Playfield::selected_count() const {
  int count = 0;
  for (const Actor& actor : actors_) {
    if (actor.selected) {
      ++count;
    }
  }
  return count;
}

int Playfield::cell_x(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].world_x / kUnitSubcell;
}

int Playfield::cell_y(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].world_y / kUnitSubcell;
}

int Playfield::world_x(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].world_x;
}

int Playfield::world_y(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].world_y;
}

int Playfield::facing(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].facing;
}

int Playfield::state(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].state;
}

bool Playfield::running(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return false;
  }
  return actors_[static_cast<size_t>(slot)].running;
}

int Playfield::step_ms(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  const Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.stepping) {
    return actor.step_ms;
  }
  return StepDuration(actor);
}

bool Playfield::idle(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return true;
  }
  const Actor& actor = actors_[static_cast<size_t>(slot)];
  return !actor.stepping && actor.path.empty();
}

std::vector<GridCell> Playfield::route(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return {};
  }
  return actors_[static_cast<size_t>(slot)].path;
}

std::vector<GridCell> Playfield::marks() const {
  std::vector<GridCell> cells;
  for (const Actor& actor : actors_) {
    if (!actor.selected) {
      continue;
    }
    cells.insert(cells.end(), actor.path.begin(), actor.path.end());
  }
  return cells;
}

std::vector<UnitPose> Playfield::Poses() const {
  std::vector<UnitPose> poses;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!actor.used) {
      continue;
    }
    UnitPose pose;
    pose.slot = i;
    pose.world_x = actor.world_x;
    pose.world_y = actor.world_y;
    pose.facing = actor.facing;
    pose.state = actor.state;
    pose.running = actor.running;
    pose.selected = actor.selected;
    poses.push_back(pose);
  }
  return poses;
}

PathBenchStats BenchPaths(const MissionMap& map, const Tileset& tiles, int units) {
  PathBenchStats stats;
  if (units < 1 || map.width <= 0 || map.height <= 0) {
    return stats;
  }
  std::vector<uint8_t> blocked(static_cast<size_t>(map.width) * static_cast<size_t>(map.height), 0);
  std::vector<GridCell> open;
  for (int y = 0; y < map.height; ++y) {
    for (int x = 0; x < map.width; ++x) {
      const int id = map.Cell(x, y);
      uint16_t flags = 0;
      if (id >= 0 && static_cast<size_t>(id) < tiles.defs.size()) {
        flags = tiles.defs[static_cast<size_t>(id)].flags;
      }
      const bool wall = CellBlocked(flags);
      blocked[static_cast<size_t>(y * map.width + x)] = wall ? 1 : 0;
      if (!wall) {
        open.push_back(GridCell{x, y});
      }
    }
  }
  if (open.empty()) {
    open.push_back(GridCell{0, 0});
  }
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < units; ++i) {
    const GridCell from = open[static_cast<size_t>(i) % open.size()];
    const GridCell to = open[static_cast<size_t>(i * 3 + open.size() / 2) % open.size()];
    const Route route = FindRoute(map.width, map.height, blocked.data(), from.x, from.y, to.x, to.y);
    if (route.reached) {
      ++stats.reached;
    }
  }
  stats.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  stats.units = units;
  return stats;
}

} // namespace bd
