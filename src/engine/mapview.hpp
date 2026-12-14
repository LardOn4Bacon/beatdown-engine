#pragma once

#include "engine/cti.hpp"
#include "engine/framebuffer.hpp"
#include "engine/mapfile.hpp"
#include "engine/palette.hpp"
#include "engine/result.hpp"
#include "engine/rle.hpp"
#include "engine/play.hpp"
#include "engine/skirmish.hpp"
#include "engine/units.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

struct MapCamera {
  int x = 0;
  int y = 0;
};

struct MapBounds {
  int min_x = 0;
  int min_y = 0;
  int max_x = 0;
  int max_y = 0;
};

struct HoverCell {
  bool on = false;
  int x = 0;
  int y = 0;
  int def = 0;
  uint16_t flags = 0;
  uint8_t z = 0;
};

struct MapImage {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> pixels;
};

struct BenchStats {
  int frames = 0;
  double avg_ms = 0;
  double p95_ms = 0;
};

// Isometric map. Draw order and anchors follow docs/formats/map.md.
// Units are queued in pass 1, before that cell's pass-1 layers.
class MapRenderer {
 public:
  std::string Load(MissionMap map, Tileset tiles, Palette palette, const LightMap* light, const GameLt* lut,
                   const GameTr* gametr);
  std::string SetUnitLayer(UnitLayer layer);

  bool loaded() const { return loaded_; }
  bool has_gametr() const { return has_gametr_; }
  bool units_on() const { return units_.on; }
  int unit_count() const { return units_.used; }
  const std::string& unit_timing() const { return units_.timing_note; }
  const MissionMap& map() const { return map_; }
  MissionMap& EditMap() { return map_; }
  const Tileset& tiles() const { return tiles_; }
  const MapBounds& bounds() const { return bounds_; }
  UnitTiming PlayTiming() const;
  void ApplyPoses(const std::vector<UnitPose>& poses);
  PathBenchStats PathBench(int units) const;

  // docs/formats/map.md: scroll origin x = H*32, y = -(H*24), as the view's top-left.
  MapCamera SpecCamera() const;
  // No --camera: frame the player's unit the way PlayCycle does, then clamp.
  // The raw scroll origin (H*32, -H*24) clamps into empty margin on a real map.
  MapCamera DefaultCamera(int view_w, int view_h) const;
  MapCamera Clamp(MapCamera camera, int view_w, int view_h) const;
  HoverCell Hit(int world_x, int world_y, int64_t time_ms) const;

  std::string Draw(Framebuffer& fb, MapCamera camera, int64_t time_ms) const;
  Result<MapImage> Overview(int scale_down, int max_side, int64_t time_ms) const;
  std::string Bench(int frames, int view_w, int view_h, BenchStats& stats) const;

 private:
  struct CachedImage {
    bool ready = false;
    bool empty = false;
    int width = 0;
    int height = 0;
    Frame frame;
  };

  int ShownDef(int x, int y, int64_t time_ms, std::string& error) const;
  bool RoofHidden(int x, int y) const;
  const Frame* Image(int index, bool dark, int width, int height, std::string& error) const;
  std::string Paint(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale,
                    int64_t time_ms) const;

  MissionMap map_;
  Tileset tiles_;
  Palette palette_;
  UnitLayer units_;
  MapBounds base_bounds_{};
  LightMap light_;
  GameLt lut_;
  bool has_light_ = false;
  bool has_lut_ = false;
  bool has_gametr_ = false;
  bool loaded_ = false;
  MapBounds bounds_{};
  mutable std::vector<CachedImage> cache_a_;
  mutable std::vector<CachedImage> cache_b_;
};

struct MapSession {
  bool active = false;
  bool listing = false;
  bool debug = false;
  // cfg.md: DisplayFPS is unread by the exe. The engine reuses it as this switch.
  bool show_fps = true;
  int list_index = 0;
  std::vector<std::string> names;
  std::string root;
  float cam_x = 0.f;
  float cam_y = 0.f;
  UnitRequest units{};

  std::string SetRoot(const std::string& data_dir);
  // camera_set uses camera as the view top-left before clamping.
  std::string OpenPath(const std::string& map_path, int view_w, int view_h, bool camera_set, MapCamera camera);
  std::string OpenListed(int view_w, int view_h);
  void Close();
  void Scroll(float dx, float dy, float cursor_x, float cursor_y, int view_w, int view_h, float dt, float speed);
  std::string Draw(Framebuffer& fb, double fps, double render_ms, int cursor_x, int cursor_y, int64_t time_ms,
                   bool chrome, bool box = false, int box_x0 = 0, int box_y0 = 0, int box_x1 = 0, int box_y1 = 0) const;

  void PlayClick(int world_x, int world_y, bool add);
  void PlayBox(int x0, int y0, int x1, int y1, bool add);
  void PlayDeselect();
  void PlaySelectIds(const std::vector<int>& ids) { play_.SelectIds(ids); }
  bool PlayOrderAt(int world_x, int world_y, bool queue, int64_t time_ms);
  bool PlayOrderCell(int cell_x, int cell_y) { return play_.Order(cell_x, cell_y, false); }
  void PlayStop();
  int PlayCycle(int dir, int view_w, int view_h);
  void PlayGroup(int which, bool assign);
  void PlayTick(int64_t dt_ms);
  FightBenchStats CombatBench(int ticks);
  int PlayUnitAt(int world_x, int world_y) const { return play_.HitAny(world_x, world_y); }
  bool PlayAttack(int slot) { return play_.Attack(slot); }
  void SetSfx(SfxFn fn, void* user) { play_.SetSfx(fn, user); }
  bool PlayDebugKill(int slot) { return play_.DebugKill(slot); }
  void LogPlay() const { play_.LogState(); }
  void SetDebugEvery(int ticks) { play_.SetDebugEvery(ticks); }
  int SelectedCount() const { return play_.selected_count(); }
  const Playfield& play() const { return play_; }
  // Single-device skirmish. Cleared for a campaign or a bare --map.
  // opponents < 0 keeps every rival gang the map already has.
  void SetSkirmish(int opponents, int variance, bool ai_player, uint32_t seed);
  void ClearSkirmish();
  bool skirmish_applied() const { return skirmish_applied_; }
  const SkirmishSetup& skirmish_setup() const { return skirmish_setup_; }

  const MapRenderer& renderer() const { return renderer_; }

 private:
  void PlaceCamera(int view_w, int view_h, bool camera_set, MapCamera camera);

  MapRenderer renderer_;
  Playfield play_;
  bool skirmish_enabled_ = false;
  bool skirmish_applied_ = false;
  int skirmish_opponents_ = -1;
  int skirmish_variance_ = kSkirmishVarianceMed;
  bool skirmish_ai_player_ = false;
  uint32_t skirmish_seed_ = 1;
  SkirmishSetup skirmish_setup_{};
};

std::string LoadMapFiles(MapRenderer& renderer, const std::string& map_path, const std::string& data_root,
                        UnitRequest units = {});
void DrawMapList(Framebuffer& fb, const std::vector<std::string>& names, int index);
std::string BenchLine(const BenchStats& stats);

} // namespace bd
