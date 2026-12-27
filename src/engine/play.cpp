#include "engine/play.hpp"

#include "engine/log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstddef>
#include <limits>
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

int RankOf(int x, int y) { return (x + y) * (kMapGrid + 1) + x; }

int ClampFormation(int value, int limit) {
  int lo = 2;
  int hi = limit - 2;
  if (hi < lo) {
    lo = 0;
    hi = std::max(0, limit - 1);
  }
  return std::clamp(value, lo, hi);
}

} // namespace

bool HasMoveBits(uint16_t flags, uint16_t mask) { return (flags & mask) == mask; }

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

int IdleGap(int pause_ms, int rand_value) { return std::max(0, pause_ms - rand_value); }

uint32_t NextRand(uint32_t seed, int& value) {
  seed = seed * 214013u + 2531011u;
  value = static_cast<int>((seed >> 16) & 0x7fffu);
  return seed;
}

Route FindRoute(int width, int height, const uint16_t* flags, const uint8_t* occupied, int sx, int sy, int gx,
                int gy, RouteScratch* scratch) {
  Route route;
  if (width <= 0 || height <= 0 || flags == nullptr) {
    return route;
  }
  if (sx < 0 || sy < 0 || gx < 0 || gy < 0 || sx >= width || sy >= height || gx >= width || gy >= height) {
    return route;
  }
  const int count = width * height;
  const int goal = gy * width + gx;
  const int start = sy * width + sx;
  if (HasMoveBits(flags[goal], 0x21)) {
    return route;
  }
  if (occupied != nullptr && occupied[goal] != 0 && start != goal) {
    return route;
  }
  if (start == goal) {
    route.reached = true;
    route.cells.push_back(GridCell{sx, sy});
    return route;
  }

  auto at = [&](int x, int y) -> uint16_t {
    if (x < 0 || y < 0 || x >= width || y >= height) {
      return kSolidFlags;
    }
    return flags[static_cast<size_t>(y * width + x)];
  };
  auto blocked_unit = [&](int x, int y) {
    if (occupied == nullptr || x < 0 || y < 0 || x >= width || y >= height) {
      return false;
    }
    return occupied[static_cast<size_t>(y * width + x)] != 0;
  };
  // docs/rules/pathing.md section 2. A neighbour is rejected when any listed test hits.
  auto allow = [&](int cx, int cy, int nx, int ny) {
    if (nx < 0 || ny < 0 || nx >= width || ny >= height) {
      return false;
    }
    if (blocked_unit(nx, ny)) {
      return false;
    }
    const int dx = nx - cx;
    const int dy = ny - cy;
    const uint16_t current = at(cx, cy);
    const uint16_t north = at(cx, cy - 1);
    const uint16_t south = at(cx, cy + 1);
    const uint16_t east = at(cx + 1, cy);
    const uint16_t west = at(cx - 1, cy);
    const uint16_t dest = at(nx, ny);
    if (dx == 0 && dy == -1) {
      return !HasMoveBits(dest, 0x09);
    }
    if (dx == 0 && dy == 1) {
      return !(HasMoveBits(dest, 0x21) || HasMoveBits(current, 0x09));
    }
    if (dx == 1 && dy == 0) {
      return !(HasMoveBits(dest, 0x21) || HasMoveBits(current, 0x11));
    }
    if (dx == -1 && dy == 0) {
      return !HasMoveBits(dest, 0x11);
    }
    if (dx == -1 && dy == -1) {
      return !(HasMoveBits(dest, 0x09) || HasMoveBits(dest, 0x11) || HasMoveBits(west, 0x11) ||
               HasMoveBits(north, 0x09));
    }
    if (dx == 1 && dy == -1) {
      return !(HasMoveBits(dest, 0x09) || HasMoveBits(current, 0x11) || HasMoveBits(north, 0x11) ||
               HasMoveBits(north, 0x09));
    }
    if (dx == 1 && dy == 1) {
      return !(HasMoveBits(dest, 0x21) || HasMoveBits(current, 0x09) || HasMoveBits(current, 0x11) ||
               HasMoveBits(east, 0x09) || HasMoveBits(south, 0x11));
    }
    if (dx == -1 && dy == 1) {
      return !(HasMoveBits(dest, 0x11) || HasMoveBits(current, 0x09) || HasMoveBits(west, 0x09) ||
               HasMoveBits(west, 0x11));
    }
    return false;
  };

  RouteScratch local;
  RouteScratch& buf = scratch != nullptr ? *scratch : local;
  if (buf.parent.size() != static_cast<size_t>(count)) {
    buf.parent.resize(static_cast<size_t>(count));
    buf.best.resize(static_cast<size_t>(count));
    buf.closed.resize(static_cast<size_t>(count));
  }
  std::fill(buf.parent.begin(), buf.parent.end(), -1);
  std::fill(buf.best.begin(), buf.best.end(), std::numeric_limits<int>::max());
  std::fill(buf.closed.begin(), buf.closed.end(), 0);
  buf.open.clear();
  std::vector<int>& parent = buf.parent;
  std::vector<int>& best = buf.best;
  std::vector<char>& closed = buf.closed;
  auto push = [&](RouteScratch::Node node) {
    auto it = buf.open.begin();
    while (it != buf.open.end() && it->f < node.f) {
      ++it;
    }
    buf.open.insert(it, node);
  };
  best[static_cast<size_t>(start)] = 0;
  const int h0 = (gx - sx) * (gx - sx) + (gy - sy) * (gy - sy);
  push(RouteScratch::Node{h0, 0, start});

  // Pushed in reverse so equal-f ties expand NW, N, NE, E, SE, S, SW, W.
  static constexpr int kDx[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
  static constexpr int kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

  int expansions = 0;
  while (!buf.open.empty()) {
    const RouteScratch::Node node = buf.open.front();
    buf.open.erase(buf.open.begin());
    if (node.g != best[static_cast<size_t>(node.index)] || closed[static_cast<size_t>(node.index)]) {
      continue;
    }
    ++expansions;
    if (expansions > kSearchLimit) {
      return route;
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
      if (route.cells.size() > static_cast<size_t>(kPathCap) || route.cells.empty() ||
          route.cells.front().x != sx || route.cells.front().y != sy) {
        route.cells.clear();
        return route;
      }
      route.reached = true;
      return route;
    }
    const int x = node.index % width;
    const int y = node.index / width;
    for (int dir = 0; dir < 8; ++dir) {
      const int nx = x + kDx[dir];
      const int ny = y + kDy[dir];
      if (!allow(x, y, nx, ny)) {
        continue;
      }
      const int next = ny * width + nx;
      if (closed[static_cast<size_t>(next)]) {
        continue;
      }
      const bool diagonal = kDx[dir] != 0 && kDy[dir] != 0;
      const int ng = node.g + (diagonal ? kDiagonalCost : kStraightCost);
      if (ng >= best[static_cast<size_t>(next)]) {
        continue;
      }
      best[static_cast<size_t>(next)] = ng;
      parent[static_cast<size_t>(next)] = node.index;
      const int dx = gx - nx;
      const int dy = gy - ny;
      const int nf = ng + dx * dx + dy * dy;
      push(RouteScratch::Node{nf, ng, next});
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

void Playfield::Reset(const MissionMap& map, const Tileset& tiles, const UnitTiming& timing, bool rival_ai) {
  // Campaign and direct maps never arm the skirmish stream. Clearing it here
  // does not draw a random number.
  variance_.Clear();
  skirmish_ = false;
  skirmish_log_.clear();
  skirmish_logged_ = 0;
  timing_ = timing;
  width_ = std::max(0, static_cast<int>(map.width));
  height_ = std::max(0, static_cast<int>(map.height));
  flags_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
  sight_.assign(flags_.size(), 0);
  z_.assign(flags_.size(), 0);
  for (int y = 0; y < height_; ++y) {
    for (int x = 0; x < width_; ++x) {
      const int id = map.Cell(x, y);
      uint16_t flags = 0;
      uint16_t sight = 0;
      uint8_t z = 0;
      if (id >= 0 && static_cast<size_t>(id) < tiles.defs.size()) {
        const TileDef& def = tiles.defs[static_cast<size_t>(id)];
        flags = def.flags;
        sight = flags;
        z = def.z;
        // pathing.md section 1: byte +1 is 0 in the file. The view builder
        // clears it on the cell's own def, and the sight tracer reads that
        // cleared byte, so an on-screen cell uses its own def. The engine
        // does not keep a stale off-screen marker, so sight stays on this def.
      }
      const size_t at = static_cast<size_t>(y * width_ + x);
      flags_[at] = flags;
      sight_[at] = sight;
      z_[at] = z;
    }
  }
  rooms_.clear();
  for (const RoomRect& room : map.rooms) {
    Room copy;
    copy.x0 = room.box.x0;
    copy.y0 = room.box.y0;
    copy.x1 = room.box.x1;
    copy.y1 = room.box.y1;
    copy.kind = room.kind;
    rooms_.push_back(copy);
  }
  shots_.clear();
  bombs_ = 0;
  tick_index_ = 0;
  cop_search_ = 0;
  cop_searched_ = false;
  gangs_ = {};
  actors_.assign(kMapUnits, {});
  for (int i = 0; i < static_cast<int>(map.units.size()) && i < kMapUnits; ++i) {
    const MapUnit& unit = map.units[static_cast<size_t>(i)];
    if (!unit.used) {
      continue;
    }
    Actor& actor = actors_[static_cast<size_t>(i)];
    actor.used = true;
    actor.seen = true;
    actor.owner = unit.owner;
    actor.player = unit.owner == kPlayerOwner && unit.hp > 0;
    actor.world_x = unit.x;
    actor.world_y = unit.y;
    actor.facing = unit.facing < 8 ? unit.facing : 0;
    actor.frame = unit.frame < 8 ? unit.frame : 0;
    actor.state = unit.state;
    actor.type = unit.type;
    actor.order = unit.order;
    actor.behavior = unit.behavior;
    actor.ammo = unit.ammo;
    actor.atk_bonus = unit.atk_bonus;
    actor.def_bonus = unit.def_bonus;
    // m1-notes.md: placed hp, max hp, ammo and cash cap are the record.
    // The type table applies only when a unit is spawned later.
    actor.hp = unit.hp;
    actor.max_hp = unit.max_hp;
    actor.cash = unit.cash;
    actor.cash_cap = unit.cash_cap;
    actor.running = unit.running != 0;
    actor.selected = actor.player && unit.selected != 0 && unit.state < 0x16 && unit.hp > 0;
    actor.target = -1;
    actor.closing = -1;
    actor.wp_count = unit.wp_count > 10 ? 10 : unit.wp_count;
    actor.wp_mode = unit.wp_mode;
    actor.wp_dir = unit.wp_dir == 0 ? 1 : unit.wp_dir;
    actor.home_cell = static_cast<int>(unit.waypoints[9]);
    for (int w = 0; w < 10; ++w) {
      actor.wp[static_cast<size_t>(w)] = static_cast<int>(unit.waypoints[w]);
      actor.wp_wait[static_cast<size_t>(w)] = unit.waits[w];
    }
    if (i < 128 && unit.owner < 4) {
      gangs_[static_cast<size_t>(unit.owner)].ever += 1;
      gangs_[static_cast<size_t>(unit.owner)].alive += 1;
    }
  }
  if (rival_ai) {
    for (int owner = kComputerOwnerLo; owner <= kComputerOwnerHi; ++owner) {
      gangs_[static_cast<size_t>(owner)].computer = 1;
    }
  }
  for (std::vector<int>& group : groups_) {
    group.clear();
  }
  group_index_ = 0;
  now_ = 0;
  have_order_ = false;
  rng_ = 1;
  note_ = "path: docs/rules/pathing.md. combat: docs/rules/combat.md (splash is centre+N+NE+E). "
          "economy: docs/rules/economy.md. ai: docs/rules/ai.md. tick 16 ms, seed 1.";
}

void Playfield::FlushVariance() {
  const std::string& decisions = variance_.decisions();
  if (decisions.size() <= skirmish_logged_) {
    return;
  }
  const std::string fresh = decisions.substr(skirmish_logged_);
  skirmish_logged_ = decisions.size();
  skirmish_log_ += fresh;
  size_t at = 0;
  while (at < fresh.size()) {
    size_t end = fresh.find('\n', at);
    if (end == std::string::npos) {
      end = fresh.size();
    }
    const std::string line = fresh.substr(at, end - at);
    if (!line.empty()) {
      Log(line);
    }
    if (end >= fresh.size()) {
      break;
    }
    at = end + 1;
  }
}

bool Playfield::VarianceUnit(int slot) const {
  // docs/engine/skirmish-ai.md. False for every campaign gang, so GangAI and
  // FollowRoute keep the ai.md path and do not touch this generator.
  if (!variance_.active() || slot < 0 || slot >= 128) {
    return false;
  }
  const Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.owner < 0 || actor.owner >= kSkirmishGangs) {
    return false;
  }
  return gangs_[static_cast<size_t>(actor.owner)].computer != 0;
}

void Playfield::BeginSkirmish(const SkirmishSetup& setup) {
  skirmish_ = true;
  skirmish_log_ = setup.log;
  if (!skirmish_log_.empty() && skirmish_log_.back() != '\n') {
    skirmish_log_ += '\n';
  }
  // docs/rules/skirmish-setup.md section 3. Free every gang 0-3 that no one
  // occupies. State 0xFE is the unused marker. The record's money, hp and ammo
  // were already copied by Reset and are left alone on the gangs we keep.
  for (int gang = 0; gang < kSkirmishGangs; ++gang) {
    if (setup.occupied[gang]) {
      continue;
    }
    const int begin = gang * kSkirmishGangSlots;
    for (int slot = begin; slot < begin + kSkirmishGangSlots && slot < static_cast<int>(actors_.size()); ++slot) {
      Actor& actor = actors_[static_cast<size_t>(slot)];
      if (!actor.used && !actor.seen) {
        continue;
      }
      if (actor.used && actor.owner >= 0 && actor.owner < kSkirmishGangs) {
        Gang& block = gangs_[static_cast<size_t>(actor.owner)];
        if (block.alive > 0) {
          block.alive -= 1;
        }
        if (block.ever > 0) {
          block.ever -= 1;
        }
      }
      actor.used = false;
      actor.seen = false;
      actor.player = false;
      actor.selected = false;
      actor.hp = 0;
      actor.order = 0;
      actor.attacking = false;
      actor.path.clear();
      actor.stepping = false;
      actor.waiting = false;
      actor.state = 0xFE;
    }
    // Counter zeroing only when the eliminate flag is on (section 3).
    if (setup.zero_counters) {
      gangs_[static_cast<size_t>(gang)].ever = 0;
      gangs_[static_cast<size_t>(gang)].alive = 0;
    }
    gangs_[static_cast<size_t>(gang)].computer = 0;
  }
  for (int gang = 0; gang < static_cast<int>(gangs_.size()) && gang < 5; ++gang) {
    gangs_[static_cast<size_t>(gang)].computer = setup.computer[gang] ? 1 : 0;
  }
  // Section 5 sets gang 4. The deviation sets the kept opponent gangs.
  // The session seed drives both this idle-pause generator and the variance
  // stream. Campaign Reset leaves rng_ at 1 and never reaches this line.
  rng_ = setup.seed;
  variance_.Arm(setup);
  note_ += " skirmish: docs/rules/skirmish-setup.md seed " + std::to_string(setup.seed) + ".";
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
  return x >= place.left + kSelectX0 && x <= place.left + kSelectX1 && y >= place.top + kSelectY0 &&
         y <= place.top + kSelectY1;
}

int Playfield::HitSlot(int world_x, int world_y) const {
  int best = -1;
  int best_rank = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!Selectable(actor) || !Inside(actor, world_x, world_y)) {
      continue;
    }
    const int rank = RankOf(actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
    if (rank >= best_rank) {
      best_rank = rank;
      best = i;
    }
  }
  return best;
}

void Playfield::Click(int world_x, int world_y, bool add) {
  const int any = HitAny(world_x, world_y);
  if (!add && any >= 0) {
    // units.md: slots 128-131 are the ammo clerk (type 17, cursor mode 10).
    // A click buys ammo for the selected member. Entry 28 does not play.
    // Slots 190-199 are the chemist (type 15, cursor mode 12). Entry 28 plays
    // only when that menu was not already open. Type 10 is not a shop.
    if (any >= 128 && any <= 131) {
      cursor_mode_ = 10;
      shop_toggles_ = 0;
      BuyAmmo();
      return;
    }
    if (any >= 190 && any <= 199) {
      if (cursor_mode_ != 12) {
        cursor_mode_ = 12;
        shop_toggles_ = 0;
        Cue(SfxId::ShopOpen, false, 0, 0);
      }
      return;
    }
  }
  const int slot = HitSlot(world_x, world_y);
  if (slot < 0) {
    if (!add) {
      cursor_mode_ = 0;
      shop_toggles_ = 0;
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

void Playfield::SelectIds(const std::vector<int>& slots) {
  Deselect();
  for (int slot : slots) {
    if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
      continue;
    }
    Actor& actor = actors_[static_cast<size_t>(slot)];
    if (Selectable(actor)) {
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

uint16_t Playfield::FlagsAt(int x, int y) const {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return kSolidFlags;
  }
  return flags_[static_cast<size_t>(y * width_ + x)];
}

bool Playfield::Occupied(int x, int y, int self) const {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return false;
  }
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (i == self) {
      continue;
    }
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!actor.used || actor.hp <= 0) {
      continue;
    }
    if (actor.world_x / kUnitSubcell == x && actor.world_y / kUnitSubcell == y) {
      return true;
    }
  }
  return false;
}

bool Playfield::Reserved(int x, int y, int self) const {
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (i == self) {
      continue;
    }
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!actor.used || actor.hp <= 0 || !actor.stepping) {
      continue;
    }
    if (actor.into_x != x || actor.into_y != y) {
      continue;
    }
    const int cx = actor.world_x / kUnitSubcell;
    const int cy = actor.world_y / kUnitSubcell;
    const int dx = std::abs(cx - x);
    const int dy = std::abs(cy - y);
    if (dx <= 1 && dy <= 1 && dx + dy > 0) {
      return true;
    }
  }
  return false;
}

bool Playfield::Taken(int x, int y, int self) const { return Occupied(x, y, self) || Reserved(x, y, self); }

void Playfield::FillOccupied(std::vector<uint8_t>& occ, int self) const {
  const size_t cells = static_cast<size_t>(width_ * height_);
  if (occ.size() != cells) {
    occ.resize(cells);
  }
  std::fill(occ.begin(), occ.end(), 0);
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (i == self) {
      continue;
    }
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!actor.used || actor.hp <= 0) {
      continue;
    }
    const int x = actor.world_x / kUnitSubcell;
    const int y = actor.world_y / kUnitSubcell;
    if (x < 0 || y < 0 || x >= width_ || y >= height_) {
      continue;
    }
    occ[static_cast<size_t>(y * width_ + x)] = 1;
  }
}

Route Playfield::Search(int self, int sx, int sy, int gx, int gy) const {
  FillOccupied(search_scratch_.occ, self);
  return FindRoute(width_, height_, flags_.data(), search_scratch_.occ.data(), sx, sy, gx, gy, &search_scratch_);
}

int Playfield::StepDuration(const Actor& actor) const {
  const UnitTimingRow& row = timing_.ForType(actor.type);
  int ms = actor.running ? row.run_step_ms : row.walk_step_ms;
  if (ms < 1) {
    ms = 1;
  }
  return ms;
}

int Playfield::Rand() {
  int value = 0;
  rng_ = NextRand(rng_, value);
  return value;
}

void Playfield::Halt(Actor& actor) {
  actor.path.clear();
  actor.stepping = false;
  actor.waiting = false;
  actor.running = false;
  actor.state = 0;
  actor.frame = 0;
  actor.last_frame = now_;
  actor.idle_timer = now_ - Rand();
  actor.route_timer = now_;
}

void Playfield::TryBegin(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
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
      Halt(actor);
      return;
    }
    if (Taken(next.x, next.y, slot)) {
      const bool final_cell = actor.path.size() == 1;
      if (final_cell || actor.order == 0x11 || actor.order == 0x12) {
        Halt(actor);
        return;
      }
      if (!actor.waiting) {
        actor.waiting = true;
        actor.wait_start = now_;
        actor.stepping = false;
        actor.state = 0;
        actor.frame = 0;
      }
      return;
    }
    actor.waiting = false;
    actor.facing = FacingForStep(dx, dy);
    actor.from_x = actor.world_x;
    actor.from_y = actor.world_y;
    actor.to_x = actor.world_x + dx * kUnitSubcell;
    actor.to_y = actor.world_y + dy * kUnitSubcell;
    actor.into_x = next.x;
    actor.into_y = next.y;
    actor.step_ms = StepDuration(actor);
    actor.step_start = now_;
    actor.stepping = true;
    actor.state = 1;
    return;
  }
  Halt(actor);
}

void Playfield::HandleWait(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.path.empty()) {
    Halt(actor);
    return;
  }
  const GridCell next = actor.path.front();
  if (!Taken(next.x, next.y, slot)) {
    actor.waiting = false;
    TryBegin(slot);
    return;
  }
  const bool due = actor.player ? (now_ - actor.wait_start > kPlayerWaitMs)
                                : (now_ - actor.wait_start >= kOtherWaitMs);
  if (!due) {
    return;
  }
  actor.waiting = false;
  if (Occupied(next.x, next.y, slot)) {
    Halt(actor);
    return;
  }
  const int cx = actor.world_x / kUnitSubcell;
  const int cy = actor.world_y / kUnitSubcell;
  const Route found = Search(slot, cx, cy, next.x, next.y);
  if (!found.reached || found.cells.empty()) {
    Halt(actor);
    return;
  }
  actor.path.assign(found.cells.begin() + 1, found.cells.end());
  TryBegin(slot);
}

void Playfield::Resolve(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.stepping && now_ - actor.step_start >= actor.step_ms) {
    actor.world_x = actor.to_x;
    actor.world_y = actor.to_y;
    if (!actor.path.empty()) {
      actor.path.erase(actor.path.begin());
    }
    actor.stepping = false;
    const int64_t end = actor.step_start + actor.step_ms;
    if (actor.path.empty()) {
      Halt(actor);
      return;
    }
    TryBegin(slot);
    if (actor.stepping) {
      actor.step_start = end;
    }
    while (actor.stepping && now_ - actor.step_start >= actor.step_ms) {
      actor.world_x = actor.to_x;
      actor.world_y = actor.to_y;
      if (!actor.path.empty()) {
        actor.path.erase(actor.path.begin());
      }
      const int64_t step_end = actor.step_start + actor.step_ms;
      actor.stepping = false;
      if (actor.path.empty()) {
        Halt(actor);
        return;
      }
      TryBegin(slot);
      if (actor.stepping) {
        actor.step_start = step_end;
      }
    }
    if (actor.stepping) {
      const int64_t elapsed = now_ - actor.step_start;
      actor.world_x = Lerp(actor.from_x, actor.to_x, elapsed, actor.step_ms);
      actor.world_y = Lerp(actor.from_y, actor.to_y, elapsed, actor.step_ms);
    }
    return;
  }
  if (actor.waiting) {
    HandleWait(slot);
    return;
  }
  if (!actor.stepping && !actor.path.empty()) {
    TryBegin(slot);
  }
}

void Playfield::AdvanceAnim(Actor& actor) {
  if (actor.waiting) {
    actor.frame = 0;
    actor.state = 0;
    return;
  }
  const UnitTimingRow& row = timing_.ForType(actor.type);
  if (actor.state == 1 || actor.state == 2) {
    int period = actor.running ? row.run_frame_ms : row.walk_frame_ms;
    if (period < kMinFramePeriodMs) {
      period = kMinFramePeriodMs;
    }
    if (now_ - actor.last_frame > period) {
      actor.frame = (actor.frame + 1) % kBankFrames;
      actor.last_frame = now_;
    }
    return;
  }
  if (actor.state != 0) {
    return;
  }
  int period = row.idle_frame_ms;
  if (period < kMinFramePeriodMs) {
    period = kMinFramePeriodMs;
  }
  const int pause = row.idle_pause_ms;
  if (actor.frame != 0) {
    if (now_ - actor.last_frame > period) {
      actor.frame = (actor.frame + 1) % kBankFrames;
      actor.last_frame = now_;
      if (actor.frame == 0) {
        actor.idle_timer = now_ - Rand();
      }
    }
    return;
  }
  if (now_ - actor.idle_timer >= pause && now_ - actor.last_frame > period) {
    actor.frame = 1;
    actor.last_frame = now_;
  }
}

bool Playfield::Issue(Actor& actor, int slot, int cell_x, int cell_y, bool queue, bool group) {
  if (!actor.path.empty() && actor.path.back().x == cell_x && actor.path.back().y == cell_y && !queue) {
    return true;
  }
  int sx = actor.world_x / kUnitSubcell;
  int sy = actor.world_y / kUnitSubcell;
  const bool keep_step = actor.stepping && !queue;
  if (keep_step) {
    sx = actor.into_x;
    sy = actor.into_y;
  } else if (queue && !actor.path.empty()) {
    sx = actor.path.back().x;
    sy = actor.path.back().y;
  }
  Route found = Search(slot, sx, sy, cell_x, cell_y);
  if (!found.reached && group) {
    int best_d = std::numeric_limits<int>::max();
    int best_x = -1;
    int best_y = -1;
    static constexpr int kDx[8] = {-1, 0, 1, 1, 1, 0, -1, -1};
    static constexpr int kDy[8] = {-1, -1, -1, 0, 1, 1, 1, 0};
    for (int dir = 0; dir < 8; ++dir) {
      const int nx = cell_x + kDx[dir];
      const int ny = cell_y + kDy[dir];
      if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_) {
        continue;
      }
      if (HasMoveBits(FlagsAt(nx, ny), 0x21) || Occupied(nx, ny, slot)) {
        continue;
      }
      const Route step = Search(slot, cell_x, cell_y, nx, ny);
      if (!step.reached) {
        continue;
      }
      const int ddx = nx - sx;
      const int ddy = ny - sy;
      const int dist = ddx * ddx + ddy * ddy;
      if (dist < best_d) {
        best_d = dist;
        best_x = nx;
        best_y = ny;
      }
    }
    if (best_x >= 0) {
      found = Search(slot, sx, sy, best_x, best_y);
    }
  }
  if (!found.reached || found.cells.empty()) {
    if (!queue) {
      if (keep_step) {
        actor.path = {GridCell{actor.into_x, actor.into_y}};
      } else {
        actor.path.clear();
        actor.stepping = false;
        actor.waiting = false;
      }
    }
    return false;
  }
  std::vector<GridCell> steps(found.cells.begin() + 1, found.cells.end());
  if (keep_step) {
    actor.path.clear();
    actor.path.push_back(GridCell{actor.into_x, actor.into_y});
    actor.path.insert(actor.path.end(), steps.begin(), steps.end());
    actor.waiting = false;
    return true;
  }
  if (queue && (!actor.path.empty() || actor.stepping)) {
    actor.path.insert(actor.path.end(), steps.begin(), steps.end());
    return true;
  }
  actor.path = std::move(steps);
  actor.stepping = false;
  actor.waiting = false;
  if (actor.path.empty()) {
    Halt(actor);
    return true;
  }
  TryBegin(slot);
  return actor.stepping || actor.waiting || !actor.path.empty();
}

bool Playfield::Order(int cell_x, int cell_y, bool queue) {
  if (width_ <= 0 || height_ <= 0) {
    return false;
  }
  if (have_order_) {
    if (cell_x == last_order_x_ && cell_y == last_order_y_) {
      return false;
    }
    if (now_ - last_order_ms_ < kOrderGapMs) {
      return false;
    }
  }
  std::vector<int> chosen;
  int min_x = 0;
  int min_y = 0;
  int max_x = 0;
  int max_y = 0;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!actor.selected || !Selectable(actor)) {
      continue;
    }
    if (chosen.empty()) {
      min_x = max_x = actor.world_x;
      min_y = max_y = actor.world_y;
    } else {
      min_x = std::min(min_x, actor.world_x);
      min_y = std::min(min_y, actor.world_y);
      max_x = std::max(max_x, actor.world_x);
      max_y = std::max(max_y, actor.world_y);
    }
    chosen.push_back(i);
  }
  if (chosen.empty()) {
    return false;
  }
  have_order_ = true;
  last_order_ms_ = now_;
  last_order_x_ = cell_x;
  last_order_y_ = cell_y;
  const bool formation = !queue && chosen.size() > 1 && (max_x - min_x) < kFormationPx && (max_y - min_y) < kFormationPx;
  const int centre_x = (min_x + max_x) / 2;
  const int centre_y = (min_y + max_y) / 2;
  const bool group = chosen.size() > 1;
  bool any = false;
  for (int slot : chosen) {
    Actor& actor = actors_[static_cast<size_t>(slot)];
    int tx = cell_x;
    int ty = cell_y;
    if (formation) {
      tx = ClampFormation(cell_x + (actor.world_x - centre_x) / kUnitSubcell, width_);
      ty = ClampFormation(cell_y + (actor.world_y - centre_y) / kUnitSubcell, height_);
    }
    actor.closing = -1;
    if (Issue(actor, slot, tx, ty, queue, group && !queue)) {
      any = true;
    }
  }
  return any;
}

void Playfield::Stop() {
  for (Actor& actor : actors_) {
    if (actor.selected) {
      actor.closing = -1;
      Halt(actor);
    }
  }
}

void Playfield::Tick(int64_t dt_ms) {
  if (dt_ms < 0) {
    dt_ms = 0;
  }
  last_dt_ = dt_ms;
  now_ += dt_ms;
  ++tick_index_;
  for (Actor& actor : actors_) {
    if (!actor.used || !actor.stepping) {
      continue;
    }
    const int64_t elapsed = now_ - actor.step_start;
    if (elapsed >= 0 && elapsed < actor.step_ms) {
      actor.world_x = Lerp(actor.from_x, actor.to_x, elapsed, actor.step_ms);
      actor.world_y = Lerp(actor.from_y, actor.to_y, elapsed, actor.step_ms);
    }
  }
  auto body = [&](int slot, bool regen_cop) {
    Actor& actor = actors_[static_cast<size_t>(slot)];
    if (!actor.used && !actor.seen) {
      return;
    }
    DeathCheck(slot);
    Timers(slot);
    if (!actor.used || actor.state >= 0x16) {
      return;
    }
    if (actor.order == 0x15 && !actor.stepping) {
      actor.path.clear();
      actor.waiting = false;
    }
    Resolve(slot);
    FinishClosing(slot);
    if (slot < 128 && actor.owner >= 0 && actor.owner < 4 && gangs_[static_cast<size_t>(actor.owner)].computer != 0 &&
        actor.order != 0x15) {
      GangAI(slot);
    } else if (slot >= 200) {
      CopAI(slot);
    } else if (slot >= 128) {
      NeutralAI(slot);
    }
    if (actor.attacking || actor.state == 3 || actor.state == 4) {
      AttackThink(slot);
    }
    if (actor.used && actor.state < 0x16) {
      AdvanceAnim(actor);
    }
    if (regen_cop) {
      Regen(slot, true);
    } else if (slot >= 128 && slot < 200) {
      Regen(slot, false);
    }
  };
  for (int i = 0; i < 128; ++i) {
    body(i, false);
  }
  for (int i = 128; i < 200; ++i) {
    body(i, false);
  }
  if (now_ - cop_search_ >= kCopSearchMs) {
    cop_searched_ = false;
    cop_search_ = now_;
  }
  for (int i = 200; i < kMapUnits; ++i) {
    body(i, true);
  }
  AdvanceShots();
  for (Gang& gang : gangs_) {
    if (gang.under != 0 && now_ >= gang.under_until) {
      gang.under = 0;
    }
  }
  if (debug_every_ > 0 && tick_index_ % debug_every_ == 0) {
    LogState();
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

int Playfield::frame_of(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return 0;
  }
  return actors_[static_cast<size_t>(slot)].frame;
}

bool Playfield::slot_seen(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return false;
  }
  return actors_[static_cast<size_t>(slot)].seen;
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
  return !actor.stepping && actor.path.empty() && !actor.waiting;
}

bool Playfield::waiting(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return false;
  }
  return actors_[static_cast<size_t>(slot)].waiting;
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
    if (!actor.used && actor.state != 0xFE) {
      continue;
    }
    if (!actor.seen) {
      continue;
    }
    UnitPose pose;
    pose.slot = i;
    pose.world_x = actor.world_x;
    pose.world_y = actor.world_y;
    pose.facing = actor.facing;
    pose.frame = actor.frame;
    pose.state = actor.state;
    pose.running = actor.running;
    pose.selected = actor.selected;
    pose.live_frame = true;
    pose.hp = actor.hp;
    pose.max_hp = actor.max_hp;
    pose.splash = actor.splash;
    pose.splash_frame = actor.splash_frame;
    poses.push_back(pose);
  }
  return poses;
}

PathBenchStats BenchPaths(const MissionMap& map, const Tileset& tiles, int units) {
  PathBenchStats stats;
  if (units < 1 || map.width <= 0 || map.height <= 0) {
    return stats;
  }
  std::vector<uint16_t> flags(static_cast<size_t>(map.width) * static_cast<size_t>(map.height), 0);
  std::vector<GridCell> open;
  for (int y = 0; y < map.height; ++y) {
    for (int x = 0; x < map.width; ++x) {
      const int id = map.Cell(x, y);
      uint16_t cell_flags = 0;
      if (id >= 0 && static_cast<size_t>(id) < tiles.defs.size()) {
        cell_flags = tiles.defs[static_cast<size_t>(id)].flags;
      }
      flags[static_cast<size_t>(y * map.width + x)] = cell_flags;
      if (!HasMoveBits(cell_flags, 0x21)) {
        open.push_back(GridCell{x, y});
      }
    }
  }
  if (open.empty()) {
    open.push_back(GridCell{0, 0});
  }
  const auto start = std::chrono::steady_clock::now();
  RouteScratch scratch;
  for (int i = 0; i < units; ++i) {
    const GridCell from = open[static_cast<size_t>(i) % open.size()];
    const GridCell to = open[static_cast<size_t>(i * 3 + open.size() / 2) % open.size()];
    const Route route = FindRoute(map.width, map.height, flags.data(), nullptr, from.x, from.y, to.x, to.y, &scratch);
    if (route.reached) {
      ++stats.reached;
    }
  }
  stats.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  stats.units = units;
  return stats;
}

} // namespace bd
