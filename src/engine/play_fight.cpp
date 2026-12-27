#include "engine/play.hpp"

#include <array>

#include "engine/font.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>

namespace bd {
namespace {

int LerpShot(int from, int to, int64_t elapsed, int64_t duration) {
  if (duration <= 0 || elapsed >= duration) {
    return to;
  }
  if (elapsed <= 0) {
    return from;
  }
  return from + static_cast<int>((static_cast<int64_t>(to - from) * elapsed) / duration);
}

int ISqrt(int64_t n) {
  if (n <= 0) {
    return 0;
  }
  int64_t x = n;
  int64_t y = (x + 1) / 2;
  while (y < x) {
    x = y;
    y = (x + n / x) / 2;
  }
  return static_cast<int>(x);
}

int AmmoNeed(int cls) {
  if (cls == 2) {
    return 2;
  }
  if (cls == 3) {
    return 3;
  }
  if (cls == 1 || cls == 4) {
    return 1;
  }
  return 0;
}

bool StopBefore(int cls, int frame) {
  if (cls == 1 && frame == 3) return true;
  if (cls == 2 && frame == 4) return true;
  if (cls == 4 && frame == 6) return true;
  if (cls == 5 && frame == 6) return true;
  return false;
}

bool StopAfter(int cls, int frame) {
  // Class 7 strikes on frame 3 and stops on that same frame, after the hit.
  if (cls == 7 && frame == 3) return true;
  if (cls == 3 && frame == 5) return true;
  if (cls == 6 && frame == 7) return true;
  return false;
}

bool Fires(int cls, int frame) {
  if (cls == 1) return frame == 2;
  if (cls == 2) return frame == 1 || frame == 3;
  if (cls == 3) return frame == 1 || frame == 3 || frame == 5;
  if (cls == 4) return frame == 0;
  if (cls == 6) return frame >= 0 && frame <= 7;
  return false;
}

int RecruitPrice(int type) {
  switch (type) {
    case 3: return 600;
    case 4: return 650;
    case 5: return 700;
    case 6: return 500;
    case 7: return 280;
    case 8: return 350;
    case 9: return 400;
    default: return -1;
  }
}

constexpr int kDx8[8] = {-1, 0, 1, 1, 1, 0, -1, -1};
constexpr int kDy8[8] = {-1, -1, -1, 0, 1, 1, 1, 0};

// A* g cost of a found route. A miss is more expensive than any real path.
// pathing.md: straight 2, diagonal 4. Used only by the skirmish seek.
int RouteCost(const Route& route) {
  if (!route.reached) {
    return 1000000000;
  }
  int cost = 0;
  for (size_t i = 1; i < route.cells.size(); ++i) {
    const int dx = std::abs(route.cells[i].x - route.cells[i - 1].x);
    const int dy = std::abs(route.cells[i].y - route.cells[i - 1].y);
    cost += (dx != 0 && dy != 0) ? kDiagonalCost : kStraightCost;
  }
  return cost;
}
constexpr int kFaceDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
constexpr int kFaceDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

} // namespace

const Playfield::Actor* Playfield::At(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return nullptr;
  }
  return &actors_[static_cast<size_t>(slot)];
}

bool Playfield::Alive(const Actor& actor) const {
  return actor.used && actor.hp > 0 && actor.state < 0x16;
}

bool Playfield::GangMember(int slot) const { return slot >= 0 && slot < 128; }

int Playfield::CentreX(int cell) const { return cell * kUnitSubcell + 17; }

int Playfield::CentreY(int cell) const { return cell * kUnitSubcell + 17; }

int Playfield::Euclid2(int x0, int y0, int x1, int y1) const {
  const int dx = x0 - x1;
  const int dy = y0 - y1;
  return dx * dx + dy * dy;
}

bool Playfield::WithinPx(const Actor& a, const Actor& b, int px) const {
  const int64_t dx = static_cast<int64_t>(a.world_x) - b.world_x;
  const int64_t dy = static_cast<int64_t>(a.world_y) - b.world_y;
  const int64_t limit = static_cast<int64_t>(px) * static_cast<int64_t>(px);
  return dx * dx + dy * dy <= limit;
}

bool Playfield::SightAt(int px, int py) const {
  if (px < 0 || py < 0 || width_ <= 0 || height_ <= 0) {
    return true;
  }
  const int cx = px / kUnitSubcell;
  const int cy = py / kUnitSubcell;
  if (cx < 0 || cy < 0 || cx >= width_ || cy >= height_) {
    return true;
  }
  const int subx = px % kUnitSubcell;
  const int suby = py % kUnitSubcell;
  const uint16_t flags = sight_[static_cast<size_t>(cy * width_ + cx)];
  if ((flags & 0x02) == 0) {
    return false;
  }
  if ((flags & 0x12) == 0x12 && subx >= 31) {
    return true;
  }
  if ((flags & 0x0a) == 0x0a && suby >= 31) {
    return true;
  }
  if ((flags & 0x82) == 0x82 && subx > 29 && suby > 29) {
    return true;
  }
  return false;
}

bool Playfield::SightBlocked(int x0, int y0, int x1, int y1) const {
  int x = x0;
  int y = y0;
  const int dx = std::abs(x1 - x0);
  const int dy = std::abs(y1 - y0);
  const int sx = x0 < x1 ? 1 : -1;
  const int sy = y0 < y1 ? 1 : -1;
  int err = dx - dy;
  const int limit = dx + dy + 2;
  for (int step = 0; step < limit && (x != x1 || y != y1); ++step) {
    const int e2 = err * 2;
    if (e2 > -dy) {
      err -= dy;
      x += sx;
    }
    if (e2 < dx) {
      err += dx;
      y += sy;
    }
    if (SightAt(x, y)) {
      return true;
    }
  }
  return false;
}

bool Playfield::MeleeWall(int cx, int cy, int nx, int ny) const {
  const int dx = nx - cx;
  const int dy = ny - cy;
  if (dx == 0 && dy == 0) {
    return false;
  }
  auto xwall = [&](int x, int y) { return (FlagsAt(x, y) & 0x51) == 0x11; };
  auto ywall = [&](int x, int y) { return (FlagsAt(x, y) & 0x49) == 0x09; };
  if (dx != 0 && dy != 0) {
    return MeleeWall(cx, cy, cx + (dx > 0 ? 1 : -1), cy) || MeleeWall(cx, cy, cx, cy + (dy > 0 ? 1 : -1));
  }
  if (dx == 1) {
    return xwall(cx, cy);
  }
  if (dx == -1) {
    return xwall(nx, ny);
  }
  if (dy == 1) {
    return ywall(cx, cy);
  }
  if (dy == -1) {
    return ywall(cx, ny);
  }
  return true;
}

void Playfield::FaceCell(Actor& actor, int cell_x, int cell_y) {
  const int dx = cell_x - actor.world_x / kUnitSubcell;
  const int dy = cell_y - actor.world_y / kUnitSubcell;
  if (dx == 0 && dy == 0) {
    return;
  }
  int sx = dx > 0 ? 1 : (dx < 0 ? -1 : 0);
  int sy = dy > 0 ? 1 : (dy < 0 ? -1 : 0);
  if (std::abs(dx) > std::abs(dy) * 2) {
    sy = 0;
  } else if (std::abs(dy) > std::abs(dx) * 2) {
    sx = 0;
  }
  actor.facing = FacingForStep(sx, sy);
}

void Playfield::FacedCell(const Actor& actor, int& x, int& y) const {
  x = actor.world_x / kUnitSubcell;
  y = actor.world_y / kUnitSubcell;
  const int face = actor.facing & 7;
  x += kFaceDx[face];
  y += kFaceDy[face];
}

int Playfield::UnitInCell(int x, int y, int ignore) const {
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (i == ignore) {
      continue;
    }
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!Alive(actor)) {
      continue;
    }
    if (actor.world_x / kUnitSubcell == x && actor.world_y / kUnitSubcell == y) {
      return i;
    }
  }
  return -1;
}

bool Playfield::InRoomKind(int x, int y, int kind) const {
  for (const Room& room : rooms_) {
    if (room.kind != kind) {
      continue;
    }
    if (x >= room.x0 && y >= room.y0 && x < room.x1 && y < room.y1) {
      return true;
    }
  }
  return false;
}

void Playfield::CancelAttack(Actor& actor) {
  actor.attacking = false;
  actor.state = 0;
  actor.frame = 0;
}

bool Playfield::PathToward(int slot, int cell_x, int cell_y) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (Issue(actor, slot, cell_x, cell_y, false, false)) {
    return true;
  }
  for (int dir = 0; dir < 8; ++dir) {
    const int nx = cell_x + kDx8[dir];
    const int ny = cell_y + kDy8[dir];
    if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_) {
      continue;
    }
    if (HasMoveBits(FlagsAt(nx, ny), 0x21) || Occupied(nx, ny, slot)) {
      continue;
    }
    if (Issue(actor, slot, nx, ny, false, false)) {
      return true;
    }
  }
  return false;
}

bool Playfield::MeleeApproach(const Actor& actor, int tx, int ty, int& dest_x, int& dest_y) const {
  if (!Occupied(tx, ty, -1)) {
    dest_x = tx;
    dest_y = ty;
    return true;
  }
  const int ax = actor.world_x / kUnitSubcell;
  const int ay = actor.world_y / kUnitSubcell;
  int best = -1;
  int best_x = 0;
  int best_y = 0;
  for (int dir = 0; dir < 8; ++dir) {
    const int nx = tx + kDx8[dir];
    const int ny = ty + kDy8[dir];
    if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_) {
      continue;
    }
    if (Occupied(nx, ny, -1) || HasMoveBits(FlagsAt(nx, ny), 0x21)) {
      continue;
    }
    const int ddx = nx - ax;
    const int ddy = ny - ay;
    const int dist = ddx * ddx + ddy * ddy;
    if (best < 0 || dist < best) {
      best = dist;
      best_x = nx;
      best_y = ny;
    }
  }
  if (best < 0) {
    return false;
  }
  dest_x = best_x;
  dest_y = best_y;
  return true;
}

bool Playfield::MeleeReach(const Actor& actor, int cell_x, int cell_y) const {
  const int ax = actor.world_x / kUnitSubcell;
  const int ay = actor.world_y / kUnitSubcell;
  const int dx = std::abs(cell_x - ax);
  const int dy = std::abs(cell_y - ay);
  // combat.md section 6: within 1 cell, Chebyshev. A diagonal neighbour counts.
  if (dx > 1 || dy > 1 || (dx == 0 && dy == 0)) {
    return false;
  }
  return !MeleeWall(ax, ay, cell_x, cell_y);
}

bool Playfield::CanStrike(const Actor& actor, const Actor& target) const {
  const int cls = timing_.ForType(actor.type).attack_class;
  if (cls == 7) {
    return MeleeReach(actor, target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
  }
  if (cls <= 0) {
    return false;
  }
  if (SightBlocked(actor.world_x, actor.world_y, target.world_x, target.world_y)) {
    return false;
  }
  // Class 6's flame is 90 px. The 350 px scan only picks the target.
  // Treating 350 as "can strike" restarts the attack forever and resets the 11 tries.
  if (cls == 6) {
    const int dx = actor.world_x - target.world_x;
    const int dy = actor.world_y - target.world_y;
    return ISqrt(static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy) <= kFlamePx;
  }
  const int see = cls == 5 ? kIllinatorPx : kShotRangePx;
  return WithinPx(actor, target, see);
}

void Playfield::FinishClosing(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.closing < 0 || actor.attacking || actor.stepping || actor.waiting || !actor.path.empty()) {
    return;
  }
  const int target = actor.closing;
  if (target < 0 || target >= static_cast<int>(actors_.size()) || !Alive(actors_[static_cast<size_t>(target)])) {
    actor.closing = -1;
    return;
  }
  const Actor& foe = actors_[static_cast<size_t>(target)];
  actor.target = target;
  actor.target_x = foe.world_x / kUnitSubcell;
  actor.target_y = foe.world_y / kUnitSubcell;
  if (!MeleeReach(actor, actor.target_x, actor.target_y)) {
    return;
  }
  actor.closing = -1;
  BeginAttack(slot, target, false);
}

bool Playfield::BeginAttack(int slot, int target, bool hold) {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return false;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!actor.used || actor.hp <= 0 || actor.order > 0x14 || actor.attacking) {
    return false;
  }
  if (timing_.ForType(actor.type).attack_class == 0) {
    return false;
  }
  actor.path.clear();
  actor.stepping = false;
  actor.waiting = false;
  actor.state = 3;
  actor.frame = 0;
  actor.attacking = true;
  actor.last_think = now_;
  actor.target = target;
  if (target >= 0 && target < static_cast<int>(actors_.size()) && actors_[static_cast<size_t>(target)].used) {
    const Actor& other = actors_[static_cast<size_t>(target)];
    actor.target_x = other.world_x / kUnitSubcell;
    actor.target_y = other.world_y / kUnitSubcell;
  }
  if (hold) {
    actor.order = 0x12;
  }
  return true;
}

bool Playfield::Attack(int target) {
  if (target < 0 || target >= static_cast<int>(actors_.size()) || !Alive(actors_[static_cast<size_t>(target)])) {
    return false;
  }
  const Actor& foe = actors_[static_cast<size_t>(target)];
  // The cell is fixed at the moment the order is given. combat.md section 2.1.
  const int tx = foe.world_x / kUnitSubcell;
  const int ty = foe.world_y / kUnitSubcell;
  bool any = false;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    Actor& actor = actors_[static_cast<size_t>(i)];
    if (!actor.selected || !Selectable(actor) || actor.attacking) {
      continue;
    }
    if (!actor.path.empty()) {
      const GridCell& last = actor.path.back();
      const int ddx = last.x - tx;
      const int ddy = last.y - ty;
      // Already walking to within 2 cells of the click. Skip this member.
      if (ddx * ddx + ddy * ddy < 4) {
        continue;
      }
    }
    actor.closing = -1;
    if (!BeginAttack(i, target, false)) {
      continue;
    }
    actor.target_x = tx;
    actor.target_y = ty;
    any = true;
  }
  return any;
}

void Playfield::SetSfx(SfxFn fn, void* user) {
  sfx_fn_ = fn;
  sfx_user_ = user;
}

void Playfield::Cue(SfxId id, bool positional, int tile_x, int tile_y) {
  if (sfx_fn_ != nullptr) {
    sfx_fn_(sfx_user_, id, positional, tile_x, tile_y);
  }
}

bool Playfield::DebugKill(int slot) {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return false;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!actor.seen || !actor.used || actor.hp <= 0 || actor.state >= 0x16) {
    return false;
  }
  actor.hp = 0;
  // Same alive-count update a lethal hit uses. No killer, so no kill tally.
  CreditKill(-1, slot);
  return true;
}

int Playfield::HitAny(int world_x, int world_y) const {
  int best = -1;
  int best_rank = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (!Alive(actor) || !Inside(actor, world_x, world_y)) {
      continue;
    }
    const int rank = (actor.world_x / kUnitSubcell + actor.world_y / kUnitSubcell) * (kMapGrid + 1) +
                     actor.world_x / kUnitSubcell;
    if (rank >= best_rank) {
      best_rank = rank;
      best = i;
    }
  }
  return best;
}

void Playfield::SpawnShot(int slot, int kind, int length, int flight) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  const int tx = CentreX(actor.target_x);
  const int ty = CentreY(actor.target_y);
  const int x0 = actor.world_x;
  const int y0 = actor.world_y;
  const int dx = tx - x0;
  const int dy = ty - y0;
  const int len = ISqrt(static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy);
  int x1 = tx;
  int y1 = ty;
  if (len > 0 && (kind != 1 || len > length)) {
    x1 = x0 + static_cast<int>((static_cast<int64_t>(dx) * length) / len);
    y1 = y0 + static_cast<int>((static_cast<int64_t>(dy) * length) / len);
  }
  int cx = x0;
  int cy = y0;
  int px = x0;
  int py = y0;
  const int adx = std::abs(x1 - x0);
  const int ady = std::abs(y1 - y0);
  const int sx = x0 < x1 ? 1 : -1;
  const int sy = y0 < y1 ? 1 : -1;
  int err = adx - ady;
  const int limit = adx + ady + 2;
  for (int step = 0; step < limit && (px != x1 || py != y1); ++step) {
    const int e2 = err * 2;
    int nx = px;
    int ny = py;
    if (e2 > -ady) {
      err -= ady;
      nx += sx;
    }
    if (e2 < adx) {
      err += adx;
      ny += sy;
    }
    if (SightAt(nx, ny)) {
      break;
    }
    px = nx;
    py = ny;
    cx = px;
    cy = py;
  }
  const int full = ISqrt(static_cast<int64_t>(x1 - x0) * (x1 - x0) + static_cast<int64_t>(y1 - y0) * (y1 - y0));
  const int clipped = ISqrt(static_cast<int64_t>(cx - x0) * (cx - x0) + static_cast<int64_t>(cy - y0) * (cy - y0));
  int time = flight;
  if (full > 0 && clipped < full) {
    time = static_cast<int>((static_cast<int64_t>(flight) * clipped) / full);
    if (time < 1) {
      time = 1;
    }
  }
  if (kind == 0) {
    if (actor.ammo > 0) {
      actor.ammo -= 1;
    }
  } else {
    actor.ammo = static_cast<uint8_t>(actor.ammo - 1);
  }
  Shot shot;
  shot.kind = kind;
  shot.owner = actor.owner;
  shot.shooter = slot;
  shot.atk = static_cast<int>(timing_.ForType(actor.type).attack) + actor.atk_bonus;
  shot.x0 = x0;
  shot.y0 = y0;
  shot.x1 = cx;
  shot.y1 = cy;
  shot.x = x0;
  shot.y = y0;
  shot.t0 = now_;
  shot.t1 = now_ + time;
  shot.frame_stamp = now_;
  shots_.push_back(shot);
}

void Playfield::ActFrame(int slot, int frame) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  const int cls = timing_.ForType(actor.type).attack_class;
  // combat.md 2.1: classes 1-4 check ammo on every think tick of the cycle.
  if (cls >= 1 && cls <= 4 && actor.ammo < AmmoNeed(cls)) {
    CancelAttack(actor);
    actor.target_x = 0;
    actor.target_y = 0;
    // combat.md: click for the local player when the attack is cancelled.
    if (actor.owner == kPlayerOwner) {
      Cue(SfxId::Click, false, 0, 0);
    }
    return;
  }
  if (StopBefore(cls, frame)) {
    actor.attacking = false;
    return;
  }
  if (cls == 7 && frame == 0) {
    const int ax = actor.world_x / kUnitSubcell;
    const int ay = actor.world_y / kUnitSubcell;
    const int dx = std::abs(actor.target_x - ax);
    const int dy = std::abs(actor.target_y - ay);
    // combat.md section 6. Not adjacent, or a wall is in the way: walk to the
    // cell stored at click time (or its nearest free neighbour) and cancel.
    // A player unit then stands idle. A computer unit still has order 0x12,
    // so the order handler starts the strike when the walk ends.
    if (dx > 1 || dy > 1 || MeleeWall(ax, ay, actor.target_x, actor.target_y)) {
      int dest_x = actor.target_x;
      int dest_y = actor.target_y;
      if (!MeleeApproach(actor, actor.target_x, actor.target_y, dest_x, dest_y)) {
        return;
      }
      PathToward(slot, dest_x, dest_y);
      actor.attacking = false;
      actor.frame = 0;
      actor.target_x = 0;
      actor.target_y = 0;
      actor.closing = -1;
      if (!actor.stepping && actor.path.empty()) {
        actor.state = 0;
      }
      return;
    }
  }
  if (cls == 7 && frame == 2) {
    Cue(SfxId::Whoosh, true, actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
  }
  if (cls == 7 && frame == 3) {
    int fx = 0;
    int fy = 0;
    FacedCell(actor, fx, fy);
    const int who = UnitInCell(fx, fy, slot);
    if (who >= 0) {
      const Actor& victim = actors_[static_cast<size_t>(who)];
      int damage = static_cast<int>(timing_.ForType(actor.type).attack) + actor.atk_bonus -
                   static_cast<int>(timing_.ForType(victim.type).defense) - victim.def_bonus;
      if (damage < 1) {
        damage = 2;
      }
      ApplyHit(who, slot, damage);
      const Actor& struck = actors_[static_cast<size_t>(who)];
      if (actor.type == 2) {
        Cue(SfxId::HitQueen, true, struck.world_x / kUnitSubcell, struck.world_y / kUnitSubcell);
      } else if (actor.type == 7 || actor.type == 8) {
        Cue(SfxId::HitMelee, true, struck.world_x / kUnitSubcell, struck.world_y / kUnitSubcell);
      }
    }
  }
  if (cls == 5 && frame == 3) {
    Cue(SfxId::Whoosh, true, actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
    SpawnShot(slot, 1, kBombPx, kBombMs);
  }
  if (cls == 6 && Fires(cls, frame)) {
    const int tx = CentreX(actor.target_x);
    const int ty = CentreY(actor.target_y);
    const int dist = ISqrt(static_cast<int64_t>(tx - actor.world_x) * (tx - actor.world_x) +
                           static_cast<int64_t>(ty - actor.world_y) * (ty - actor.world_y));
    if (frame != 0 || dist <= kFlamePx) {
      if (frame == 0 && dist <= kFlamePx) {
        Cue(SfxId::Flame, true, actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
      }
      SpawnShot(slot, 2, kFlamePx, kFlameMs);
    }
  }
  if (cls >= 1 && cls <= 4 && Fires(cls, frame)) {
    SpawnShot(slot, 0, kBulletPx, kBulletMs);
    const int tx = actor.world_x / kUnitSubcell;
    const int ty = actor.world_y / kUnitSubcell;
    if (cls == 1 || cls == 2) {
      Cue(SfxId::Gunshot, true, tx, ty);
    } else if (cls == 3 && frame == 1) {
      Cue(SfxId::Burst, true, tx, ty);
    } else if (cls == 4) {
      Cue(SfxId::HeavyShot, true, tx, ty);
    }
  }
  if (StopAfter(cls, frame)) {
    actor.attacking = false;
  }
}

void Playfield::AttackThink(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.state != 3 && actor.state != 4) {
    return;
  }
  int think = timing_.ForType(actor.type).think_ms;
  if (think < 1) {
    think = 1;
  }
  if (now_ - actor.last_think <= think) {
    return;
  }
  FaceCell(actor, actor.target_x, actor.target_y);
  const int frame = actor.frame;
  if (actor.attacking) {
    ActFrame(slot, frame);
  }
  if (!actor.used || actor.state == 0 || actor.state >= 0x16) {
    return;
  }
  actor.frame = frame + 1;
  actor.last_think = now_;
  if (actor.frame > 7) {
    actor.state = 0;
    actor.frame = 0;
    actor.attacking = false;
  }
}

void Playfield::HitCell(Shot& shot, int cx, int cy, bool stop, bool& hit) {
  const int who = UnitInCell(cx, cy, shot.shooter);
  if (who < 0) {
    return;
  }
  const Actor& victim = actors_[static_cast<size_t>(who)];
  if (victim.owner == shot.owner) {
    return;
  }
  int damage = shot.atk;
  if (shot.kind == 0) {
    damage -= static_cast<int>(timing_.ForType(victim.type).defense);
    damage -= victim.def_bonus;
    if (damage < 1) {
      damage = 1;
    }
  } else {
    damage -= victim.def_bonus;
    if (damage < 1) {
      damage = 1;
    }
  }
  ApplyHit(who, shot.shooter, damage);
  if (stop) {
    hit = true;
    shot.live = false;
  }
}

void Playfield::WalkShot(Shot& shot, int x0, int y0, int x1, int y1, bool stop) {
  int x = x0;
  int y = y0;
  const int dx = std::abs(x1 - x0);
  const int dy = std::abs(y1 - y0);
  const int sx = x0 < x1 ? 1 : -1;
  const int sy = y0 < y1 ? 1 : -1;
  int err = dx - dy;
  int last_x = x0 / kUnitSubcell;
  int last_y = y0 / kUnitSubcell;
  bool hit = false;
  const int limit = dx + dy + 2;
  for (int step = 0; step < limit && !hit; ++step) {
    if (x == x1 && y == y1) {
      break;
    }
    const int e2 = err * 2;
    if (e2 > -dy) {
      err -= dy;
      x += sx;
    }
    if (e2 < dx) {
      err += dx;
      y += sy;
    }
    const int cx = x / kUnitSubcell;
    const int cy = y / kUnitSubcell;
    if (cx != last_x || cy != last_y) {
      last_x = cx;
      last_y = cy;
      HitCell(shot, cx, cy, stop, hit);
    }
  }
}

void Playfield::AdvanceShots() {
  for (Shot& shot : shots_) {
    if (!shot.live) {
      continue;
    }
    if (shot.kind == 10 || shot.kind == 11) {
      if (shot.updates > 0) {
        shot.updates -= 1;
      }
      if (shot.updates <= 0) {
        shot.live = false;
      }
      continue;
    }
    if (shot.kind == 1 && now_ - shot.frame_stamp > kBombSpinMs) {
      shot.frame = (shot.frame + 1) % 8;
      shot.frame_stamp = now_;
    }
    if (shot.kind == 2 && shot.frame < 17 && now_ - shot.frame_stamp > kFlameAnimMs) {
      shot.frame += 1;
      shot.frame_stamp = now_;
    }
    const int64_t span = std::max<int64_t>(1, shot.t1 - shot.t0);
    const int64_t elapsed = now_ - shot.t0;
    const bool arrived = elapsed >= span;
    const int nx = arrived ? shot.x1 : LerpShot(shot.x0, shot.x1, elapsed, span);
    const int ny = arrived ? shot.y1 : LerpShot(shot.y0, shot.y1, elapsed, span);
    if (shot.kind == 0 || shot.kind == 2) {
      const bool pixel = last_dt_ > (1000 / 15);
      if (pixel) {
        bool dummy = false;
        WalkShot(shot, shot.x, shot.y, nx, ny, shot.kind == 0);
        (void)dummy;
      } else if (shot.live) {
        bool hit = false;
        HitCell(shot, nx / kUnitSubcell, ny / kUnitSubcell, shot.kind == 0, hit);
      }
    }
    shot.x = nx;
    shot.y = ny;
    if (!shot.live || !arrived) {
      continue;
    }
    if (shot.kind == 0) {
      const int cell_x = shot.x / kUnitSubcell;
      const int cell_y = shot.y / kUnitSubcell;
      shot.x = CentreX(cell_x);
      shot.y = CentreY(cell_y);
      shot.kind = 10;
      shot.updates = kPuffUpdates;
      continue;
    }
    if (shot.kind == 2) {
      shot.live = false;
      continue;
    }
    if (shot.kind == 1) {
      const int cell_x = shot.x / kUnitSubcell;
      const int cell_y = shot.y / kUnitSubcell;
      shot.x = CentreX(cell_x);
      shot.y = CentreY(cell_y);
      bombs_ += 1;
      Cue(SfxId::Explosion, true, cell_x, cell_y);
      auto splash = [&](int x, int y, bool centre) {
        const int who = UnitInCell(x, y, -1);
        if (who < 0) {
          return;
        }
        const int damage = shot.atk - actors_[static_cast<size_t>(who)].def_bonus + (centre ? 10 : 0);
        ApplyHit(who, shot.shooter, damage);
      };
      splash(cell_x, cell_y, true);
      if (cell_y - 1 > 1) {
        splash(cell_x, cell_y - 1, false);
      }
      if (cell_y - 1 > 1 && cell_x + 1 < width_) {
        splash(cell_x + 1, cell_y - 1, false);
      }
      if (cell_x + 1 < width_) {
        splash(cell_x + 1, cell_y, false);
      }
      if (cell_x - 1 < 1) {
        splash(cell_x - 1, cell_y, false);
        splash(cell_x - 1, cell_y - 1, false);
      }
      shot.kind = 11;
      shot.updates = kFireUpdates;
    }
  }
  shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Shot& shot) { return !shot.live; }), shots_.end());
}

void Playfield::ApplyHit(int victim, int attacker, int damage) {
  if (victim < 0 || victim >= static_cast<int>(actors_.size())) {
    return;
  }
  Actor& actor = actors_[static_cast<size_t>(victim)];
  if (!Alive(actor)) {
    return;
  }
  actor.hp -= damage;
  actor.splash = true;
  actor.splash_frame = 0;
  actor.splash_stamp = now_;
  if (actor.owner >= 0 && actor.owner < static_cast<int>(gangs_.size())) {
    Gang& gang = gangs_[static_cast<size_t>(actor.owner)];
    const bool already = gang.under != 0 && now_ < gang.under_until;
    gang.under = 1;
    gang.under_until = now_ + kUnderAttackMs;
    if (!already && actor.owner == kPlayerOwner) {
      Cue(SfxId::UnderAttack, false, 0, 0);
    }
  }
  if (actor.hp <= 0) {
    CreditKill(attacker, victim);
  } else {
    React(victim, attacker);
  }
}

void Playfield::CreditKill(int killer, int victim) {
  Actor& actor = actors_[static_cast<size_t>(victim)];
  if (victim < 128 && actor.owner >= 0 && actor.owner < 4) {
    Gang& gang = gangs_[static_cast<size_t>(actor.owner)];
    if (gang.alive > 0) {
      gang.alive -= 1;
    }
  }
  if (killer < 0 || killer >= static_cast<int>(actors_.size())) {
    return;
  }
  const int owner = actors_[static_cast<size_t>(killer)].owner;
  if (owner < 0 || owner >= static_cast<int>(gangs_.size())) {
    return;
  }
  Gang& gang = gangs_[static_cast<size_t>(owner)];
  if (victim >= 0 && victim < 128) {
    gang.kills[victim / 32] += 1;
  } else if (victim >= 200 && victim <= 215) {
    gang.cops += 1;
  } else if (victim >= 132 && victim <= 169) {
    gang.pedestrians += 1;
  } else if (victim >= 170 && victim <= 189) {
    gang.hookers += 1;
  }
}

void Playfield::Cuff(int slot, int ms) {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  actor.order = 0x15;
  actor.cuff_until = now_ + ms;
  actor.selected = false;
  actor.attacking = false;
  actor.player = actor.owner == kPlayerOwner && actor.hp > 0;
  if (!actor.stepping) {
    actor.path.clear();
    actor.waiting = false;
  } else if (actor.path.size() > 1) {
    actor.path.resize(1);
  }
}

int Playfield::NearestCop(int x, int y, int exclude) const {
  int best = -1;
  int best_d = 0;
  for (int i = 200; i <= 215 && i < static_cast<int>(actors_.size()); ++i) {
    if (i == exclude) {
      continue;
    }
    const Actor& cop = actors_[static_cast<size_t>(i)];
    if (!Alive(cop)) {
      continue;
    }
    const int dist = Euclid2(x, y, cop.world_x, cop.world_y);
    if (best < 0 || dist < best_d) {
      best = i;
      best_d = dist;
    }
  }
  return best;
}

void Playfield::ReportCrime(int criminal, int victim, int code) {
  if (criminal < 0 || criminal >= static_cast<int>(actors_.size())) {
    return;
  }
  int cuff_ms = 0;
  if (code == 1) cuff_ms = kCrimeMugMs;
  else if (code == 2) cuff_ms = kCrimeHitMs;
  else if (code == 6) cuff_ms = kCrimeCandyMs;
  else return;
  const Actor& crook = actors_[static_cast<size_t>(criminal)];
  const bool victim_cop = victim >= 0 && victim < static_cast<int>(actors_.size()) && actors_[static_cast<size_t>(victim)].type == 16;
  int near_x = crook.world_x;
  int near_y = crook.world_y;
  int exclude = -1;
  if (victim_cop) {
    near_x = actors_[static_cast<size_t>(victim)].world_x;
    near_y = actors_[static_cast<size_t>(victim)].world_y;
    exclude = victim;
  }
  const int cop = NearestCop(near_x, near_y, exclude);
  if (cop < 0) {
    return;
  }
  Actor& officer = actors_[static_cast<size_t>(cop)];
  if (officer.order > 0x10) {
    return;
  }
  if (Euclid2(officer.world_x, officer.world_y, crook.world_x, crook.world_y) > kCopFarPx * kCopFarPx) {
    return;
  }
  Cue(SfxId::Whistle, true, officer.world_x / kUnitSubcell, officer.world_y / kUnitSubcell);
  if (!victim_cop && Euclid2(officer.world_x, officer.world_y, crook.world_x, crook.world_y) <= kCopClosePx * kCopClosePx &&
      !SightBlocked(officer.world_x, officer.world_y, crook.world_x, crook.world_y)) {
    Cuff(criminal, cuff_ms);
    return;
  }
  officer.target = criminal;
  officer.path_tries = 0;
  if (victim_cop) {
    officer.order = 0x12;
    officer.ammo = 20;
    if (!officer.attacking) {
      BeginAttack(cop, criminal, true);
    }
  } else {
    officer.order = 0x11;
    PathToward(cop, crook.world_x / kUnitSubcell, crook.world_y / kUnitSubcell);
  }
}

void Playfield::React(int victim, int attacker) {
  if (attacker < 0 || victim < 0) {
    return;
  }
  Actor& actor = actors_[static_cast<size_t>(victim)];
  const Actor& foe = actors_[static_cast<size_t>(attacker)];
  if (foe.owner == actor.owner || actor.type == 10) {
    return;
  }
  const bool gang = GangMember(attacker);
  const int cls = timing_.ForType(actor.type).attack_class;
  auto pedestrian = [&]() {
    if (actor.order > 10) {
      return;
    }
    if (cls != 0) {
      BeginAttack(victim, attacker, false);
    } else {
      const int cop = NearestCop(actor.world_x, actor.world_y, -1);
      actor.order = 0x13;
      actor.target = cop;
      if (cop >= 0) {
        PathToward(victim, actors_[static_cast<size_t>(cop)].world_x / kUnitSubcell,
                   actors_[static_cast<size_t>(cop)].world_y / kUnitSubcell);
      }
    }
    if (gang) {
      ReportCrime(attacker, victim, 2);
    }
  };
  // units.md: type 14 is the hooker. Type 15 is the chemist (slots 190-199)
  // and does not use the hooker flee. Type 10 already returned above.
  if (actor.type == 15) {
    return;
  }
  if (actor.type == 14 || (victim >= 170 && victim <= 189)) {
    const int cop = NearestCop(actor.world_x, actor.world_y, -1);
    actor.order = 0x13;
    actor.target = cop;
    if (cop >= 0) {
      PathToward(victim, actors_[static_cast<size_t>(cop)].world_x / kUnitSubcell,
                 actors_[static_cast<size_t>(cop)].world_y / kUnitSubcell);
    }
    if (gang) {
      ReportCrime(attacker, victim, 2);
    }
    return;
  }
  if (victim >= 132 && victim <= 169) {
    pedestrian();
    return;
  }
  if (actor.type == 16) {
    const bool idle = actor.order < 0x11 && !actor.attacking;
    if (idle && foe.order != 0x15) {
      actor.ammo = 20;
      BeginAttack(victim, attacker, true);
      ReportCrime(attacker, victim, 2);
    } else {
      pedestrian();
    }
    return;
  }
  if (victim >= 128 && victim <= 131) {
    if (!actor.attacking && actor.order != 0x15 && actor.order != 0x12) {
      BeginAttack(victim, attacker, true);
    }
    return;
  }
  if (victim < 128) {
    if (actor.attacking || actor.order == 0x15) {
      return;
    }
    if (actor.player) {
      // combat.md 2.1, ai.md section 4: idle is state 0 with the attack flag clear.
      // One cycle only. A walk (state 1) or a cycle already running does not swing.
      if (actor.state == 0 && !actor.attacking) {
        BeginAttack(victim, attacker, false);
      }
      return;
    }
    // ai.md section 3. Only a computer-run gang counterattacks. A human rival does not.
    if (actor.owner < 0 || actor.owner >= static_cast<int>(gangs_.size()) ||
        gangs_[static_cast<size_t>(actor.owner)].computer == 0) {
      return;
    }
    actor.ammo = 60;
    if (actor.order != 0x12) {
      BeginAttack(victim, attacker, true);
    }
  }
}

void Playfield::CloseIn(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.target < 0 || !Alive(actors_[static_cast<size_t>(actor.target)])) {
    actor.order = 0;
    actor.target = -1;
    return;
  }
  const Actor& target = actors_[static_cast<size_t>(actor.target)];
  const int limit = timing_.ForType(actor.type).attack_class == 7 ? kMeleeClosePx : kRangedClosePx;
  if (std::abs(actor.world_x - target.world_x) > limit || std::abs(actor.world_y - target.world_y) > limit) {
    PathToward(slot, target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
  } else if (!actor.attacking) {
    BeginAttack(slot, actor.target, true);
  }
}

void Playfield::FollowRoute(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.order != 0 || actor.attacking || actor.stepping || actor.waiting || !actor.path.empty()) {
    return;
  }
  if (actor.wp_count <= 0) {
    return;
  }
  const int index = std::clamp(actor.wp_index, 0, actor.wp_count - 1);
  int wait_ms = actor.wp_wait[static_cast<size_t>(index)];
  // Non-original extra on the record wait. Inactive variance adds nothing,
  // so a campaign route compares the record alone (docs/rules/ai.md section 3).
  if (VarianceUnit(slot)) {
    wait_ms += variance_.IdleExtra(slot, actor.owner, index);
    FlushVariance();
  }
  if (now_ - actor.route_timer < wait_ms) {
    return;
  }
  int next = index;
  if (actor.wp_mode == 0) {
    next = (index + 1) % actor.wp_count;
  } else {
    int dir = actor.wp_dir == 0 ? 1 : actor.wp_dir;
    next = index + dir;
    if (next >= actor.wp_count || next < 0) {
      dir = -dir;
      actor.wp_dir = dir;
      next = index + dir;
    }
    if (next < 0 || next >= actor.wp_count) {
      next = index;
    }
  }
  const int cell = actor.wp[static_cast<size_t>(next)];
  int gx = cell % kMapGrid;
  int gy = cell / kMapGrid;
  if (gx < 0 || gy < 0 || gx >= width_ || gy >= height_ || Occupied(gx, gy, slot) || HasMoveBits(FlagsAt(gx, gy), 0x21)) {
    for (int dir = 0; dir < 8; ++dir) {
      const int nx = gx + kDx8[dir];
      const int ny = gy + kDy8[dir];
      if (nx >= 0 && ny >= 0 && nx < width_ && ny < height_ && !Occupied(nx, ny, slot) &&
          !HasMoveBits(FlagsAt(nx, ny), 0x21)) {
        gx = nx;
        gy = ny;
        break;
      }
    }
  }
  actor.wp_index = next;
  PathToward(slot, gx, gy);
}

void Playfield::GangAI(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!Alive(actor) || actor.order == 0x15) {
    return;
  }
  // Non-original hold. docs/engine/skirmish-ai.md. Campaign variance is inactive,
  // so this does not return and does not draw a random number.
  if (VarianceUnit(slot) && variance_.Holding(slot, now_)) {
    return;
  }
  const int cls = timing_.ForType(actor.type).attack_class;
  const int see = cls == 5 ? kIllinatorPx : kShotRangePx;
  if (actor.order == 0x12) {
    // combat.md 2.4: the handler runs when the member is standing. Mid-walk
    // and mid-cycle do not look at the target.
    if (actor.state != 0 || actor.stepping || actor.waiting || !actor.path.empty() || actor.attacking) {
      return;
    }
    if (actor.target < 0 || actors_[static_cast<size_t>(actor.target)].hp <= 0) {
      actor.order = 0;
      actor.target = -1;
      actor.attacking = false;
      actor.chase_hp = -1;
      if (VarianceUnit(slot)) {
        variance_.Release(slot);
      }
      return;
    }
    const Actor& target = actors_[static_cast<size_t>(actor.target)];
    const bool los = !SightBlocked(actor.world_x, actor.world_y, target.world_x, target.world_y);
    if (WithinPx(actor, target, see) && los) {
      // Jitter is timing only. Range, LOS and ammo stay the ai.md rules.
      if (VarianceUnit(slot) && variance_.Delay(slot, actor.owner, now_, true)) {
        FlushVariance();
        return;
      }
      actor.ammo = 20;
      BeginAttack(slot, actor.target, true);
      FlushVariance();
      return;
    }
    // Counter starts at 1. Above 10 drops the order before another re-path.
    // The next idle scan can pick the same slot again. ai.md section 3.
    if (actor.path_tries > kGangRepathMax) {
      actor.order = 0;
      actor.target = -1;
      actor.path_tries = 0;
      actor.chase_hp = -1;
      actor.attacking = false;
      if (VarianceUnit(slot)) {
        variance_.Release(slot);
      }
      return;
    }
    actor.path_tries += 1;
    if (VarianceUnit(slot) && variance_.Delay(slot, actor.owner, now_, false)) {
      actor.path_tries -= 1;
      FlushVariance();
      return;
    }
    PathToward(slot, target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
    FlushVariance();
    return;
  }
  if (actor.order != 0) {
    return;
  }
  // Non-original opening pause before the ai.md scan. Campaign returns above
  // only for a real order, and never takes this branch.
  if (VarianceUnit(slot) && !actor.stepping && actor.path.empty() && !actor.waiting &&
      variance_.IdleGate(slot, actor.owner, now_)) {
    FlushVariance();
    return;
  }
  int found = -1;
  for (int i = 0; i < 128; ++i) {
    if (i == slot) {
      continue;
    }
    const Actor& other = actors_[static_cast<size_t>(i)];
    if (!Alive(other) || other.owner == actor.owner || !GangMember(i)) {
      continue;
    }
    if (!WithinPx(actor, other, see)) {
      continue;
    }
    if (SightBlocked(actor.world_x, actor.world_y, other.world_x, other.world_y)) {
      continue;
    }
    found = i;
    break;
  }
  int mate = -1;
  int mate_d = 0;
  if (found < 0 && last_dt_ <= 1000 / 9) {
    for (int i = 0; i < 128; ++i) {
      const Actor& other = actors_[static_cast<size_t>(i)];
      if (i == slot || !Alive(other) || other.owner != actor.owner || other.order != 0x12 || other.target < 0) {
        continue;
      }
      if (!WithinPx(actor, other, kAllyPx)) {
        continue;
      }
      if (SightBlocked(actor.world_x, actor.world_y, other.world_x, other.world_y)) {
        continue;
      }
      const int dist = Euclid2(actor.world_x, actor.world_y, other.world_x, other.world_y);
      if (mate < 0 || dist < mate_d) {
        mate = other.target;
        mate_d = dist;
      }
    }
  }
  int pick = found >= 0 ? found : mate;
  // Focus-fire: the scan found nobody, so this member would take a mate's target.
  // Hard always does, and does not roll. Softer difficulties often keep their own target.
  if (found < 0 && mate >= 0 && VarianceUnit(slot) && !variance_.TakeAssist(slot, actor.owner)) {
    pick = -1;
  }
  // Non-original re-pick among the same valid targets the scan just accepted.
  // The first slot stays the choice unless this gang's variance says otherwise.
  if (VarianceUnit(slot) && found >= 0) {
    std::array<int, 128> valid{};
    int valid_count = 0;
    for (int i = 0; i < 128; ++i) {
      if (i == slot) {
        continue;
      }
      const Actor& other = actors_[static_cast<size_t>(i)];
      if (!Alive(other) || other.owner == actor.owner || !GangMember(i)) {
        continue;
      }
      if (!WithinPx(actor, other, see)) {
        continue;
      }
      if (SightBlocked(actor.world_x, actor.world_y, other.world_x, other.world_y)) {
        continue;
      }
      valid[static_cast<size_t>(valid_count)] = i;
      ++valid_count;
    }
    if (valid_count > 1 && variance_.RepickNow(slot, actor.owner)) {
      const int index = variance_.Choose(valid_count, actor.owner);
      int alt = valid[static_cast<size_t>(index)];
      // Hard keeps Choose. Softer difficulties do not switch onto the lowest-hp unit.
      if (variance_.AvoidWeakest() && alt != found) {
        int weak = -1;
        int weak_hp = 0;
        for (int v = 0; v < valid_count; ++v) {
          const int hp = actors_[static_cast<size_t>(valid[static_cast<size_t>(v)])].hp;
          if (weak < 0 || hp < weak_hp) {
            weak = valid[static_cast<size_t>(v)];
            weak_hp = hp;
          }
        }
        if (alt == weak) {
          alt = found;
        }
      }
      if (alt != found) {
        variance_.NoteRepick(slot, actor.owner, found, alt);
        found = alt;
        pick = alt;
      }
    }
    FlushVariance();
  }
  if (pick >= 0 && Alive(actors_[static_cast<size_t>(pick)])) {
    actor.ammo = 20;
    actor.target = pick;
    actor.order = 0x12;
    // 0x40ca30 resets the retry counter to 1 when the order is given.
    actor.path_tries = 1;
    actor.chase_hp = actors_[static_cast<size_t>(pick)].hp;
    const Actor& target = actors_[static_cast<size_t>(pick)];
    const bool los = !SightBlocked(actor.world_x, actor.world_y, target.world_x, target.world_y);
    // ai.md: a member already walking closes in at 231 px / 53 px. Standing
    // members inside 350 px (310 for Illinator) with a clear line attack.
    if (actor.stepping) {
      CloseIn(slot);
    } else if (WithinPx(actor, target, see) && los) {
      if (VarianceUnit(slot) && variance_.Delay(slot, actor.owner, now_, true)) {
        FlushVariance();
        return;
      }
      BeginAttack(slot, pick, true);
    } else {
      if (VarianceUnit(slot) && variance_.Delay(slot, actor.owner, now_, false)) {
        // The first path has not happened yet. The next pass counts it as try 1.
        actor.path_tries = 0;
        FlushVariance();
        return;
      }
      PathToward(slot, target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
    }
    FlushVariance();
    return;
  }
  // No route on an mp map, and the scan found nobody. Campaign variance is
  // inactive, so this is not taken and FollowRoute runs as before.
  if (VarianceUnit(slot) && actor.wp_count <= 0) {
    SeekEnemy(slot);
    FlushVariance();
    return;
  }
  FollowRoute(slot);
  FlushVariance();
}

void Playfield::SeekEnemy(int slot) {
  if (!VarianceUnit(slot)) {
    return;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (actor.order != 0 || actor.attacking) {
    return;
  }
  const int gang = actor.owner;
  if (gang < 0 || gang >= kSkirmishGangs) {
    return;
  }
  const bool moving = actor.stepping || !actor.path.empty() || actor.waiting;
  // Keep the current path until the cadence. A hold that is not moving still
  // looks, so an enemy walking into range can wake it.
  if (moving && !variance_.SeekDue(slot, now_, false, false)) {
    return;
  }
  const int ax = actor.world_x / kUnitSubcell;
  const int ay = actor.world_y / kUnitSubcell;
  const bool near_start = variance_.NearStart(slot, ax, ay);

  struct Foe {
    int slot = -1;
    int dist2 = 0;
    int gang = 0;
  };
  std::array<Foe, 128> foes{};
  int foe_count = 0;
  int nearest = -1;
  int nearest_d = 0;
  for (int i = 0; i < 128; ++i) {
    if (i == slot) {
      continue;
    }
    const Actor& other = actors_[static_cast<size_t>(i)];
    if (!Alive(other) || other.owner == actor.owner || !GangMember(i)) {
      continue;
    }
    if (other.owner < 0 || other.owner >= kSkirmishGangs) {
      continue;
    }
    const int dist = Euclid2(actor.world_x, actor.world_y, other.world_x, other.world_y);
    foes[static_cast<size_t>(foe_count)] = Foe{i, dist, other.owner};
    ++foe_count;
    if (nearest < 0 || dist < nearest_d || (dist == nearest_d && i < nearest)) {
      nearest = i;
      nearest_d = dist;
    }
  }
  if (foe_count == 0 || nearest < 0) {
    return;
  }
  const bool enemy_close = WithinPx(actor, actors_[static_cast<size_t>(nearest)], variance_.AggroPx());
  const Gang& block = gangs_[static_cast<size_t>(gang)];
  const bool dropped = block.alive < block.ever;
  int max_enemy = 0;
  for (int other = 0; other < kSkirmishGangs; ++other) {
    if (other == gang) {
      continue;
    }
    const int count = gangs_[static_cast<size_t>(other)].alive;
    if (count > max_enemy) {
      max_enemy = count;
    }
  }
  if (!variance_.SeekDue(slot, now_, enemy_close, dropped)) {
    return;
  }
  std::sort(foes.begin(), foes.begin() + foe_count, [](const Foe& a, const Foe& b) {
    if (a.dist2 != b.dist2) {
      return a.dist2 < b.dist2;
    }
    return a.slot < b.slot;
  });

  int mates = 0;
  int alive_n = 0;
  int alive_index = 0;
  const int begin = gang * kSkirmishGangSlots;
  for (int i = begin; i < begin + kSkirmishGangSlots && i < 128; ++i) {
    const Actor& mate = actors_[static_cast<size_t>(i)];
    if (!Alive(mate) || mate.owner != gang) {
      continue;
    }
    if (i < slot) {
      ++alive_index;
    }
    ++alive_n;
    if (i != slot) {
      ++mates;
    }
  }
  // Keep part of a softer gang at home. Hard commits everyone and does not note.
  // After the finish clock every living member leaves, so a home guard cannot
  // sit out a match the other gang will not walk into.
  if (!variance_.FinishDue(now_) && !variance_.Committed(alive_index, alive_n, now_) && near_start && !enemy_close) {
    variance_.HoldHome(slot, gang, now_);
    return;
  }

  auto centroid = [&](int which, int& cx, int& cy) {
    int sx = 0;
    int sy = 0;
    int count = 0;
    const int block_begin = which * kSkirmishGangSlots;
    for (int i = block_begin; i < block_begin + kSkirmishGangSlots && i < 128; ++i) {
      const Actor& member = actors_[static_cast<size_t>(i)];
      if (!Alive(member) || member.owner != which) {
        continue;
      }
      sx += member.world_x / kUnitSubcell;
      sy += member.world_y / kUnitSubcell;
      ++count;
    }
    if (count <= 0 || width_ <= 0 || height_ <= 0) {
      cx = ax;
      cy = ay;
      return;
    }
    cx = sx / count;
    cy = sy / count;
    if (cx < 0) {
      cx = 0;
    }
    if (cy < 0) {
      cy = 0;
    }
    if (cx >= width_) {
      cx = width_ - 1;
    }
    if (cy >= height_) {
      cy = height_ - 1;
    }
  };

  const SkirmishAiVariance::SeekPlan plan = variance_.PlanSeek(slot, gang, now_, near_start, enemy_close, dropped,
                                                               foe_count, mates >= 1, block.alive, max_enemy);
  if (plan.act == SkirmishAiVariance::SeekPlan::Act::Wait) {
    return;
  }
  if (plan.act == SkirmishAiVariance::SeekPlan::Act::Regroup) {
    int cx = ax;
    int cy = ay;
    centroid(gang, cx, cy);
    const bool walked = PathToward(slot, cx, cy);
    variance_.NoteSeek(slot, gang, "decide=seek regroup cell=" + std::to_string(cx) + "," + std::to_string(cy) +
                                      " walked=" + (walked ? "1" : "0"));
    if (!walked) {
      variance_.SeekAgain(slot, now_ + 240);
    }
    return;
  }

  int index = plan.enemy_index;
  if (index < 0 || index >= foe_count) {
    index = 0;
  }
  const Foe& foe = foes[static_cast<size_t>(index)];
  if (index != 0) {
    variance_.NoteSeek(slot, gang,
                       "decide=seek repick from=" + std::to_string(foes[0].slot) + " to=" + std::to_string(foe.slot));
  }
  const Actor& enemy = actors_[static_cast<size_t>(foe.slot)];
  const int mx = enemy.world_x / kUnitSubcell;
  const int my = enemy.world_y / kUnitSubcell;
  int cx = mx;
  int cy = my;
  centroid(foe.gang, cx, cy);
  const int member_cost = RouteCost(Search(slot, ax, ay, mx, my));
  int centroid_cost = member_cost;
  if (cx != mx || cy != my) {
    centroid_cost = RouteCost(Search(slot, ax, ay, cx, cy));
  }
  int dest_x = mx;
  int dest_y = my;
  const char* via = "member";
  if (centroid_cost < member_cost) {
    dest_x = cx;
    dest_y = cy;
    via = "centroid";
  }
  bool walked = PathToward(slot, dest_x, dest_y);
  if (!walked && (dest_x != mx || dest_y != my)) {
    walked = PathToward(slot, mx, my);
    dest_x = mx;
    dest_y = my;
    via = "member";
  } else if (!walked && (cx != mx || cy != my)) {
    walked = PathToward(slot, cx, cy);
    dest_x = cx;
    dest_y = cy;
    via = "centroid";
  }
  variance_.NoteSeek(slot, gang,
                     "decide=seek hunt enemy=" + std::to_string(foe.slot) + " cell=" + std::to_string(dest_x) + "," +
                         std::to_string(dest_y) + " via=" + via + " member-cost=" + std::to_string(member_cost) +
                         " centroid-cost=" + std::to_string(centroid_cost) + " walked=" + (walked ? "1" : "0"));
  if (!walked) {
    variance_.SeekAgain(slot, now_ + 240);
  }
}

void Playfield::CopAI(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!Alive(actor)) {
    return;
  }
  if (actor.order == 0x11) {
    if (actor.target < 0 || !Alive(actors_[static_cast<size_t>(actor.target)])) {
      actor.order = 0;
      actor.target = -1;
      return;
    }
    const Actor& target = actors_[static_cast<size_t>(actor.target)];
    if (Euclid2(actor.world_x, actor.world_y, target.world_x, target.world_y) <= kCopClosePx * kCopClosePx &&
        !SightBlocked(actor.world_x, actor.world_y, target.world_x, target.world_y)) {
      Cuff(actor.target, 30000);
      actor.order = 0;
      actor.target = -1;
      return;
    }
    if (actor.path.empty() && !actor.stepping) {
      if (actor.path_tries >= kCopChaseGiveUp) {
        actor.order = 0;
        actor.target = -1;
        return;
      }
      actor.path_tries += 1;
      PathToward(slot, target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
    }
    return;
  }
  if (actor.order == 0x12) {
    if (actor.target < 0 || !Alive(actors_[static_cast<size_t>(actor.target)])) {
      actor.order = 0;
      actor.target = -1;
      return;
    }
    const Actor& target = actors_[static_cast<size_t>(actor.target)];
    const bool los = !SightBlocked(actor.world_x, actor.world_y, target.world_x, target.world_y);
    if (WithinPx(actor, target, kAllyPx) && los && !actor.attacking) {
      actor.ammo = 20;
      actor.path_tries = 0;
      BeginAttack(slot, actor.target, true);
    } else if (!actor.attacking && actor.path.empty() && !actor.stepping) {
      if (actor.path_tries >= kCopFightGiveUp) {
        actor.order = 0;
        actor.target = -1;
        return;
      }
      actor.path_tries += 1;
      PathToward(slot, target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
    }
    return;
  }
  if (!cop_searched_ && actor.order < 0x11) {
    cop_searched_ = true;
    int best = -1;
    int best_d = 0;
    const int sx = actor.world_x / kUnitSubcell;
    const int sy = actor.world_y / kUnitSubcell;
    for (int i = 0; i < 128; ++i) {
      const Actor& other = actors_[static_cast<size_t>(i)];
      if (!Alive(other) || other.order == 0x15) {
        continue;
      }
      const int cx = other.world_x / kUnitSubcell;
      const int cy = other.world_y / kUnitSubcell;
      if (std::abs(cx - sx) > 6 || std::abs(cy - sy) > 6) {
        continue;
      }
      const int dist = (cx - sx) * (cx - sx) + (cy - sy) * (cy - sy);
      if (dist * 4 >= 289) {
        continue;
      }
      if (!InRoomKind(cx, cy, 5)) {
        continue;
      }
      if (best < 0 || dist < best_d) {
        best = i;
        best_d = dist;
      }
    }
    if (best >= 0) {
      const Actor& other = actors_[static_cast<size_t>(best)];
      const int cx = other.world_x / kUnitSubcell;
      const int cy = other.world_y / kUnitSubcell;
      if (PathToward(slot, cx, cy)) {
        actor.order = 0x11;
        actor.target = best;
        actor.path_tries = 0;
        Cue(SfxId::Whistle, true, actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
        return;
      }
    }
  }
  if (actor.order == 0) {
    FollowRoute(slot);
  }
}

void Playfield::NeutralAI(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!Alive(actor)) {
    return;
  }
  if (actor.order == 0x0a && actor.target >= 170 && actor.target <= 189) {
    const Actor& hooker = actors_[static_cast<size_t>(actor.target)];
    if (Alive(hooker) && actor.world_x == hooker.world_x && actor.world_y == hooker.world_y) {
      const int pay = 50 + static_cast<int>(now_ % 50);
      const int room = std::max(0, hooker.cash_cap - hooker.cash);
      const int got = std::min(pay, room);
      actors_[static_cast<size_t>(actor.target)].cash += got;
      actor.order = 0x0e;
      actor.busy_until = now_ + kJohnBusyMs;
      actors_[static_cast<size_t>(actor.target)].order = 0x0e;
      actors_[static_cast<size_t>(actor.target)].busy_until = now_ + kHookerBusyMs;
      ShowCash(actors_[static_cast<size_t>(actor.target)]);
      return;
    }
  }
  if (actor.order == 0 && actor.behavior == kJohnBehavior && actor.wp_count > 0) {
    const int index = std::clamp(actor.wp_index, 0, actor.wp_count - 1);
    if (now_ - actor.route_timer >= actor.wp_wait[static_cast<size_t>(index)] && (now_ % 100) > 34) {
      int best = -1;
      int best_d = 0;
      for (int i = 170; i <= 189 && i < static_cast<int>(actors_.size()); ++i) {
        const Actor& hooker = actors_[static_cast<size_t>(i)];
        if (!Alive(hooker) || hooker.order >= 10) {
          continue;
        }
        const int dist = Euclid2(actor.world_x, actor.world_y, hooker.world_x, hooker.world_y);
        if (best < 0 || dist < best_d) {
          best = i;
          best_d = dist;
        }
      }
      if (best >= 0) {
        actor.order = 0x0a;
        actor.target = best;
        PathToward(slot, actors_[static_cast<size_t>(best)].world_x / kUnitSubcell,
                   actors_[static_cast<size_t>(best)].world_y / kUnitSubcell);
        return;
      }
    }
  }
  if (actor.type == 14 && actor.order == 0x0f && actor.target >= 0) {
    const Actor& don = actors_[static_cast<size_t>(actor.target)];
    const int manhattan = (std::abs(actor.world_x - don.world_x) + std::abs(actor.world_y - don.world_y)) & ~1;
    if (Alive(don) && manhattan <= kPayPx) {
      const int moved = Pay(actor, actors_[static_cast<size_t>(actor.target)], actor.cash);
      if (don.owner >= 0 && don.owner < 4) {
        gangs_[static_cast<size_t>(don.owner)].pimp += moved;
      }
      ShowCash(actor);
      Cue(SfxId::Cash, true, actor.world_x / kUnitSubcell, actor.world_y / kUnitSubcell);
      actor.order = 0;
      actor.target = -1;
      return;
    }
  }
  if (actor.order == 0) {
    FollowRoute(slot);
  }
}

void Playfield::DeathCheck(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!actor.seen) {
    return;
  }
  if (actor.state >= 0x16) {
    if (actor.state == 0x16) {
      if (now_ - actor.death_stamp > kDeathFrameMs) {
        actor.frame += 1;
        actor.death_stamp = now_;
        if (actor.frame > 7) {
          actor.state = 0x17;
          actor.frame = 0;
          actor.death_stamp = now_;
        }
      }
    } else if (actor.state == 0x17) {
      if (actor.frame < 7 && now_ - actor.death_stamp >= kBleedFrameMs) {
        actor.frame += 1;
        actor.death_stamp = now_;
      } else if (actor.frame >= 7 && now_ - actor.death_stamp > kBleedHoldMs) {
        actor.state = 0x18;
        actor.frame = 0;
        actor.fade = 0;
        actor.death_stamp = now_;
      }
    } else if (actor.state == 0x18 && now_ - actor.death_stamp >= kFadeStepMs) {
      actor.fade += 1;
      actor.death_stamp = now_;
      if (actor.fade >= 2) {
        if (actor.type == 14) {
          const int cell = actor.home_cell;
          int hx = cell % kMapGrid;
          int hy = cell / kMapGrid;
          if (hx < 0 || hy < 0 || hx >= width_ || hy >= height_) {
            hx = actor.world_x / kUnitSubcell;
            hy = actor.world_y / kUnitSubcell;
          }
          actor.world_x = hx * kUnitSubcell;
          actor.world_y = hy * kUnitSubcell;
          actor.hp = actor.max_hp > 0 ? actor.max_hp : static_cast<int>(timing_.ForType(14).max_hp);
          actor.cash = 0;
          actor.state = 0;
          actor.frame = 0;
          actor.order = 0;
          actor.used = true;
          actor.busy_until = now_ + kHookerRestMs;
          return;
        }
        actor.used = false;
        actor.state = 0xFE;
        actor.selected = false;
      }
    }
    return;
  }
  if (!actor.used || actor.hp > 0) {
    return;
  }
  if (actor.type == 14) {
    const int cx = actor.world_x / kUnitSubcell;
    const int cy = actor.world_y / kUnitSubcell;
    const int who = UnitInCell(cx, cy, -1);
    if (who < 0 || who == slot) {
      const int cell = actor.home_cell;
      int hx = cell % kMapGrid;
      int hy = cell / kMapGrid;
      if (hx < 0 || hy < 0 || hx >= width_ || hy >= height_) {
        hx = cx;
        hy = cy;
      }
      actor.world_x = hx * kUnitSubcell;
      actor.world_y = hy * kUnitSubcell;
      actor.hp = actor.max_hp > 0 ? actor.max_hp : static_cast<int>(timing_.ForType(14).max_hp);
      actor.cash = 0;
      actor.order = 0;
      actor.attacking = false;
      actor.path.clear();
      actor.stepping = false;
      actor.waiting = false;
      actor.state = 0;
      actor.frame = 0;
      actor.selected = false;
      actor.busy_until = now_ + kHookerRestMs;
      return;
    }
  }
  actor.state = 0x16;
  actor.frame = 0;
  actor.death_stamp = now_;
  actor.order = 0;
  actor.candy = 0;
  actor.splash = false;
  actor.attacking = false;
  actor.selected = false;
  actor.path.clear();
  actor.stepping = false;
  actor.waiting = false;
  actor.player = false;
  // units.md: one death sound for the female types, another for everyone else.
  const int dx = actor.world_x / kUnitSubcell;
  const int dy = actor.world_y / kUnitSubcell;
  if (actor.type == 2 || actor.type == 5 || actor.type == 13 || actor.type == 14) {
    Cue(SfxId::DeathFemale, true, dx, dy);
  } else {
    Cue(SfxId::DeathOther, true, dx, dy);
  }
}

void Playfield::Timers(int slot) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!actor.seen) {
    return;
  }
  if (actor.splash && now_ - actor.splash_stamp > kSplashStepMs) {
    actor.splash_frame += 1;
    actor.splash_stamp = now_;
    if (actor.splash_frame > 7) {
      actor.splash = false;
    }
  }
  if (actor.cash_marker && now_ - actor.marker_stamp > kSplashStepMs) {
    actor.marker_frame += 1;
    actor.marker_stamp = now_;
    if (actor.marker_frame >= kMarkerSteps) {
      actor.cash_marker = false;
    }
  }
  if (actor.order == 0x15 && actor.cuff_until != 0 && now_ >= actor.cuff_until) {
    actor.order = 0;
    actor.player = actor.owner == kPlayerOwner && actor.hp > 0 && actor.state < 0x16;
  }
  if (actor.busy_until != 0 && now_ >= actor.busy_until && actor.order == 0x0e) {
    actor.order = 0;
    actor.busy_until = 0;
    if (actor.type == 14) {
      int best = -1;
      for (int i = 0; i < 128; ++i) {
        const Actor& don = actors_[static_cast<size_t>(i)];
        if (!Alive(don) || don.type != 1) {
          continue;
        }
        if (Euclid2(actor.world_x, actor.world_y, don.world_x, don.world_y) > kDonPx * kDonPx) {
          continue;
        }
        if (i > best) {
          best = i;
        }
      }
      if (best >= 0) {
        actor.order = 0x0f;
        actor.target = best;
        PathToward(slot, actors_[static_cast<size_t>(best)].world_x / kUnitSubcell,
                   actors_[static_cast<size_t>(best)].world_y / kUnitSubcell);
      }
    }
  }
}

void Playfield::Regen(int slot, bool cop) {
  Actor& actor = actors_[static_cast<size_t>(slot)];
  if (!Alive(actor)) {
    return;
  }
  const int period = cop ? kCopRegenMs : kNeutralRegenMs;
  const int cap = cop ? static_cast<int>(timing_.ForType(actor.type).max_hp) : actor.max_hp;
  int guard = 0;
  while (now_ - actor.regen_stamp >= period && guard < 8) {
    actor.regen_stamp += period;
    if (cap > 0 && actor.hp < cap) {
      actor.hp = std::min(cap, actor.hp + 5);
    }
    if (!cop && actor.cash < actor.cash_cap) {
      actor.cash = std::min(actor.cash_cap, actor.cash + 5);
    }
    ++guard;
  }
}

void Playfield::ShowCash(Actor& actor) {
  actor.cash_marker = true;
  actor.marker_frame = 0;
  actor.marker_stamp = now_;
}

int Playfield::Pay(Actor& from, Actor& to, int amount) {
  if (amount > from.cash) {
    amount = from.cash;
  }
  if (amount < 0) {
    amount = 0;
  }
  const int room = std::max(0, to.cash_cap - to.cash);
  const int moved = std::min(amount, room);
  from.cash -= moved;
  to.cash += moved;
  return moved;
}

int Playfield::SelectedLeader() const {
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (actor.selected && Selectable(actor) && actor.type < 3) {
      return i;
    }
  }
  return -1;
}

bool Playfield::Recruit(int type) {
  const int price = RecruitPrice(type);
  const int leader = SelectedLeader();
  if (price < 0 || leader < 0) {
    return false;
  }
  Actor& boss = actors_[static_cast<size_t>(leader)];
  if (boss.cash < price) {
    return false;
  }
  const int begin = boss.owner * 32;
  int slot = -1;
  for (int i = begin; i < begin + 32 && i < 128; ++i) {
    if (!actors_[static_cast<size_t>(i)].used) {
      slot = i;
      break;
    }
  }
  if (slot < 0) {
    return false;
  }
  const int cx = boss.world_x / kUnitSubcell;
  const int cy = boss.world_y / kUnitSubcell;
  int nx = -1;
  int ny = -1;
  for (int dir = 0; dir < 8; ++dir) {
    const int x = cx + kDx8[dir];
    const int y = cy + kDy8[dir];
    if (x < 0 || y < 0 || x >= width_ || y >= height_) {
      continue;
    }
    if (HasMoveBits(FlagsAt(x, y), 0x21) || Occupied(x, y, leader)) {
      continue;
    }
    nx = x;
    ny = y;
    break;
  }
  if (nx < 0) {
    return false;
  }
  boss.cash -= price;
  Actor& born = actors_[static_cast<size_t>(slot)];
  born = Actor{};
  born.used = true;
  born.seen = true;
  born.owner = boss.owner;
  born.player = boss.owner == kPlayerOwner;
  born.type = type;
  born.world_x = nx * kUnitSubcell;
  born.world_y = ny * kUnitSubcell;
  born.hp = static_cast<int>(timing_.ForType(type).max_hp);
  born.max_hp = born.hp;
  born.cash_cap = static_cast<int>(timing_.ForType(type).cash_cap);
  born.state = 0;
  if (boss.owner >= 0 && boss.owner < 4) {
    gangs_[static_cast<size_t>(boss.owner)].alive += 1;
    gangs_[static_cast<size_t>(boss.owner)].ever += 1;
  }
  Cue(SfxId::Recruit, false, 0, 0);
  return true;
}

bool Playfield::Mug(int victim) {
  if (victim < 0 || victim >= static_cast<int>(actors_.size())) {
    return false;
  }
  Actor& target = actors_[static_cast<size_t>(victim)];
  if (!target.used || target.cash_marker) {
    return false;
  }
  std::vector<int> chosen;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if (actor.selected && Selectable(actor)) {
      chosen.push_back(i);
    }
  }
  if (chosen.empty()) {
    return false;
  }
  int mugger = -1;
  for (int slot : chosen) {
    Actor& actor = actors_[static_cast<size_t>(slot)];
    if (actor.cash >= actor.cash_cap) {
      continue;
    }
    if (Euclid2(actor.world_x, actor.world_y, target.world_x, target.world_y) <= kMugPx * kMugPx &&
        !SightBlocked(actor.world_x, actor.world_y, target.world_x, target.world_y)) {
      mugger = slot;
      break;
    }
  }
  if (mugger < 0) {
    if (chosen.size() == 1) {
      return PathToward(chosen[0], target.world_x / kUnitSubcell, target.world_y / kUnitSubcell);
    }
    return false;
  }
  Actor& actor = actors_[static_cast<size_t>(mugger)];
  const bool dead = target.hp <= 0 || target.state >= 0x16;
  if (!dead) {
    const int half = static_cast<int>(timing_.ForType(actor.type).max_hp) / 2;
    if ((now_ % 100) < 40 && actor.hp >= half && timing_.ForType(target.type).attack_class != 0) {
      BeginAttack(victim, mugger, false);
      return true;
    }
    const int cop = NearestCop(target.world_x, target.world_y, -1);
    target.order = 0x13;
    target.target = cop;
    if (cop >= 0) {
      PathToward(victim, actors_[static_cast<size_t>(cop)].world_x / kUnitSubcell,
                 actors_[static_cast<size_t>(cop)].world_y / kUnitSubcell);
    }
    ReportCrime(mugger, victim, 1);
    if (target.cash_cap > 15) {
      target.cash_cap = std::max(15, target.cash_cap - 5);
    }
  }
  const int moved = Pay(target, actor, target.cash);
  if (actor.owner >= 0 && actor.owner < 4) {
    if (dead) {
      gangs_[static_cast<size_t>(actor.owner)].looted += moved;
    } else {
      gangs_[static_cast<size_t>(actor.owner)].mugged += moved;
    }
  }
  ShowCash(actor);
  Cue(SfxId::Cash, false, 0, 0);
  return true;
}

bool Playfield::BuyAmmo() {
  int slot = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (actors_[static_cast<size_t>(i)].selected && Selectable(actors_[static_cast<size_t>(i)])) {
      slot = i;
      break;
    }
  }
  if (slot < 0) {
    return false;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  const int cap = actor.type == 0 ? 128 : 64;
  if (actor.cash < 40 || actor.ammo >= cap) {
    return false;
  }
  actor.cash -= 40;
  actor.ammo = std::min(cap, actor.ammo + 16);
  Cue(SfxId::AmmoClick, false, 0, 0);
  return true;
}

bool Playfield::BuyCandy(int which) {
  int price = 0;
  if (which == 0) price = 60;
  else if (which == 1) price = 70;
  else if (which == 2) price = 100;
  else if (which == 3) price = 180;
  else return false;
  int slot = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (actors_[static_cast<size_t>(i)].selected && Selectable(actors_[static_cast<size_t>(i)])) {
      slot = i;
      break;
    }
  }
  if (slot < 0 || actors_[static_cast<size_t>(slot)].cash < price) {
    return false;
  }
  Actor& actor = actors_[static_cast<size_t>(slot)];
  actor.cash -= price;
  const bool limited = (which == 0 && actor.def_bonus >= 7) || (which == 1 && actor.atk_bonus >= 6);
  if (!limited) {
    if (which == 0) {
      actor.def_bonus += 1;
      actor.max_hp = std::max(1, actor.max_hp - 6);
      actor.hp += 20;
    } else if (which == 1) {
      actor.atk_bonus += 2;
      actor.max_hp = std::max(1, actor.max_hp - 8);
      actor.hp += 10;
    } else if (which == 2) {
      actor.hp = std::min(actor.max_hp, actor.hp + 50);
    } else {
      actor.hp = std::min(actor.max_hp, actor.hp + 100);
    }
    if (which == 0 || which == 1) {
      actor.candy = which == 0 ? (actor.candy | 1) : (actor.candy | 2);
      actor.candy_ms = std::max(0, actor.candy_ms - 20);
    }
    const SfxId candy = which == 0 ? SfxId::Nopain : which == 1 ? SfxId::Crazz : which == 2 ? SfxId::HealV : SfxId::HealX;
    Cue(candy, false, 0, 0);
  }
  ReportCrime(slot, -1, 6);
  return true;
}

bool Playfield::GiveCash(int receiver) {
  if (receiver < 0 || receiver >= static_cast<int>(actors_.size())) {
    return false;
  }
  int slot = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (actors_[static_cast<size_t>(i)].selected && Selectable(actors_[static_cast<size_t>(i)])) {
      slot = i;
      break;
    }
  }
  if (slot < 0 || slot == receiver) {
    return false;
  }
  Actor& from = actors_[static_cast<size_t>(slot)];
  Actor& to = actors_[static_cast<size_t>(receiver)];
  if (!to.used || to.owner != from.owner) {
    return false;
  }
  const int moved = Pay(from, to, std::min(20, from.cash));
  if (moved > 0) {
    Cue(SfxId::GiveCash, false, 0, 0);
  }
  return moved > 0;
}

void Playfield::SetDebugEvery(int ticks) { debug_every_ = ticks > 0 ? ticks : 0; }

void Playfield::SetSeed(uint32_t seed) { rng_ = seed == 0 ? 1 : seed; }

int Playfield::hp(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->hp;
}

int Playfield::max_hp(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->max_hp;
}

int Playfield::cash(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->cash;
}

int Playfield::ammo(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->ammo;
}

int Playfield::order_of(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->order;
}

int Playfield::owner(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->owner;
}

int Playfield::unit_type(int slot) const {
  const Actor* actor = At(slot);
  return actor == nullptr ? 0 : actor->type;
}

int Playfield::alive(int gang) const {
  if (gang < 0 || gang >= static_cast<int>(gangs_.size())) {
    return 0;
  }
  return gangs_[static_cast<size_t>(gang)].alive;
}

int Playfield::computer_gangs() const {
  int count = 0;
  for (int i = 0; i < static_cast<int>(gangs_.size()); ++i) {
    if (gangs_[static_cast<size_t>(i)].computer != 0) {
      ++count;
    }
  }
  return count;
}

bool Playfield::computer_run(int gang) const {
  if (gang < 0 || gang >= static_cast<int>(gangs_.size())) {
    return false;
  }
  return gangs_[static_cast<size_t>(gang)].computer != 0;
}

int Playfield::score(int gang) const {
  if (gang < 0 || gang >= 4) {
    return 0;
  }
  const Gang& block = gangs_[static_cast<size_t>(gang)];
  if (block.ever == 0) {
    return 0;
  }
  int others = 0;
  for (int i = 0; i < 4; ++i) {
    if (i != gang) {
      others += block.kills[i];
    }
  }
  const int lost = block.ever - block.alive;
  return 500 * others + 300 * block.cops + 200 * block.pedestrians + 200 * block.hookers - 250 * lost +
         100 * block.ever + 5 * (block.looted + block.mugged + block.pimp);
}

std::string Playfield::DebugLine(int slot) const {
  if (slot < 0 || slot >= static_cast<int>(actors_.size())) {
    return {};
  }
  const Actor& actor = actors_[static_cast<size_t>(slot)];
  const int gang_score = (actor.owner >= 0 && actor.owner < 4) ? score(actor.owner) : 0;
  return "unit " + std::to_string(slot) + " cell " + std::to_string(actor.world_x / kUnitSubcell) + "," +
         std::to_string(actor.world_y / kUnitSubcell) + " state " + std::to_string(actor.state) + " hp " +
         std::to_string(actor.hp) + " cash " + std::to_string(actor.cash) + " score " + std::to_string(gang_score) +
         " order " + std::to_string(actor.order) + " ammo " + std::to_string(actor.ammo) + " selected " +
         std::to_string(selected_count());
}

void Playfield::LogState() const {
  Log("sim now=" + std::to_string(now_) + " bombs=" + std::to_string(bombs_) + " seed=" + std::to_string(rng_) +
      " ai=" + std::to_string(computer_gangs()));
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    const Actor& actor = actors_[static_cast<size_t>(i)];
    if ((!actor.used && actor.state != 0xFE) || !actor.seen) {
      continue;
    }
    Log(DebugLine(i));
  }
}

void Playfield::DrawShots(Framebuffer& fb, int camera_x, int camera_y) const {
  for (const Shot& shot : shots_) {
    if (!shot.live) {
      continue;
    }
    int lift = 0;
    if (shot.kind == 1) {
      const int64_t span = std::max<int64_t>(1, shot.t1 - shot.t0);
      int64_t elapsed = now_ - shot.t0;
      if (elapsed < 0) elapsed = 0;
      if (elapsed > span) elapsed = span;
      lift = static_cast<int>((4 * static_cast<int64_t>(kFireBombArcPeak) * elapsed * (span - elapsed)) / (span * span));
    }
    int z = 96;
    const int cx = shot.x / kUnitSubcell;
    const int cy = shot.y / kUnitSubcell;
    if (cx >= 0 && cy >= 0 && cx < width_ && cy < height_) {
      z = z_[static_cast<size_t>(cy * width_ + cx)];
    }
    const UnitPlace place = PlaceUnit(shot.x, shot.y, z);
    Color color = kShotBullet;
    if (shot.kind == 1) color = kShotBomb;
    else if (shot.kind == 2) color = kShotFlame;
    else if (shot.kind == 11) color = kShotFire;
    int sx = place.left + kUnitFootX - camera_x;
    int sy = place.top + kUnitFootY - lift - camera_y;
    if (shot.kind == 11) {
      sx += 24;
      sy += 24;
    }
    fb.FillRect(sx - 2, sy - 2, 5, 5, color);
  }
}

void Playfield::DrawHud(Framebuffer& fb) const {
  int slot = -1;
  for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
    if (actors_[static_cast<size_t>(i)].selected) {
      slot = i;
      break;
    }
  }
  std::string line = "CASH -";
  if (slot >= 0) {
    line = "CASH " + std::to_string(actors_[static_cast<size_t>(slot)].cash) + " SCORE " + std::to_string(score(kPlayerOwner));
  }
  const int width = TextWidth(line, 1);
  int x = fb.width() - width - 4;
  if (x < 2) {
    x = 2;
  }
  fb.FillRect(x - 2, 1, width + 4, 9, kHudBack);
  DrawText(fb, x, 2, line, kHudInk, 1);
}

} // namespace bd
