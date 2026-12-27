#include "engine/mapview.hpp"

#include "engine/datadir.hpp"
#include "engine/font.hpp"
#include "engine/log.hpp"
#include "engine/sprites.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

namespace bd {
namespace {

constexpr int kCellW = 64;
constexpr int kCellH = 48;
constexpr int kHalfW = 32;
constexpr int kHalfH = 24;
constexpr int kOverviewCap = 4096;
constexpr int kOverviewHard = 8192;
constexpr float kEdgeMargin = 24.f;
constexpr Color kClear{0, 0, 0, 255};
constexpr Color kInk{232, 224, 208, 255};
constexpr Color kPanel{18, 22, 28, 255};
constexpr Color kFocus{244, 208, 63, 255};
constexpr Color kBad{220, 80, 70, 255};

int FloorDiv(int value, int scale) {
  if (scale <= 1) {
    return value;
  }
  if (value >= 0) {
    return value / scale;
  }
  return -(((-value) + scale - 1) / scale);
}

bool DiamondContains(int cell_x, int cell_y, int world_x, int world_y) {
  const int sx = (cell_x - cell_y) * kHalfW;
  const int sy = (cell_x + cell_y) * kHalfH;
  const long long dx = static_cast<long long>(world_x) - (sx + kHalfW);
  const long long dy = static_cast<long long>(world_y) - (sy + kHalfH);
  const long long adx = dx < 0 ? -dx : dx;
  const long long ady = dy < 0 ? -dy : dy;
  return adx * kHalfH + ady * kHalfW <= static_cast<long long>(kHalfW) * kHalfH;
}

std::string Hex4(unsigned value) {
  char text[8];
  std::snprintf(text, sizeof text, "%04X", value & 0xffffu);
  return text;
}

void Crosshair(Framebuffer& fb, int x, int y) {
  const Color black{0, 0, 0, 255};
  fb.FillRect(x - 5, y - 1, 11, 3, black);
  fb.FillRect(x - 1, y - 5, 3, 11, black);
  fb.FillRect(x - 4, y, 9, 1, kInk);
  fb.FillRect(x, y - 4, 1, 9, kInk);
}

std::string FindNamed(const std::string& directory, const std::string& filename, const std::string& root) {
  if (!directory.empty()) {
    const ResolvedPath beside = FindFileInDir(directory, filename);
    if (beside.error.empty()) {
      return beside.path;
    }
  }
  if (!root.empty()) {
    const DataDirList found = FindFilesNamed(root, filename);
    if (found.error.empty() && !found.files.empty()) {
      const ResolvedPath resolved = ResolveDataFile(root, found.files.front());
      if (resolved.error.empty()) {
        return resolved.path;
      }
    }
  }
  return {};
}

Result<Palette> PaletteFromDat(const std::string& path) {
  const FileBytes bytes = ReadFileBytes(path);
  if (!bytes.error.empty()) {
    return Result<Palette>::Fail(bytes.error);
  }
  auto archive = ParseArchive(bytes.bytes.data(), bytes.bytes.size());
  if (!archive) {
    return Result<Palette>::Fail(archive.error);
  }
  if (archive.value.entries.size() <= 4) {
    return Result<Palette>::Fail("BEATDOWN.DAT has no bmp entry 4");
  }
  const ArchiveEntry& entry = archive.value.entries[4];
  if (entry.kind != ArchiveEntry::Kind::Bmp || !entry.error.empty() || entry.image.palette.colors.empty()) {
    return Result<Palette>::Fail(entry.error.empty() ? "BEATDOWN.DAT entry 4 is not a BMP palette" : entry.error);
  }
  return Result<Palette>::Success(entry.image.palette);
}

// decoder answer 2026-12-07, spec PR pending: .cti uses the colour table of
// BEATDOWN.DAT bmp entry 4. No grayscale stand-in.
Result<Palette> LoadGamePalette(const std::string& beside, const std::string& root) {
  std::vector<std::string> candidates;
  const std::string next_to = FindNamed(beside, "beatdown.dat", "");
  if (!next_to.empty()) {
    candidates.push_back(next_to);
  }
  if (!beside.empty()) {
    const std::filesystem::path parent = std::filesystem::path(beside).parent_path();
    const std::string up = FindNamed(parent.string(), "beatdown.dat", "");
    if (!up.empty()) {
      candidates.push_back(up);
    }
  }
  if (!root.empty()) {
    const DataDirList found = FindFilesNamed(root, "beatdown.dat");
    if (!found.error.empty()) {
      return Result<Palette>::Fail(found.error);
    }
    for (const std::string& rel : found.files) {
      const ResolvedPath resolved = ResolveDataFile(root, rel);
      if (resolved.error.empty()) {
        candidates.push_back(resolved.path);
      }
    }
  }
  std::string last = "game palette is BEATDOWN.DAT entry 4";
  for (const std::string& path : candidates) {
    auto palette = PaletteFromDat(path);
    if (palette) {
      return palette;
    }
    last = palette.error;
  }
  return Result<Palette>::Fail(last);
}

} // namespace

std::string BenchLine(const BenchStats& stats) {
  char text[96];
  std::snprintf(text, sizeof text, "bench frames=%d avg=%.2f ms p95=%.2f ms", stats.frames, stats.avg_ms,
                stats.p95_ms);
  return text;
}

std::string MapRenderer::SetUnitLayer(UnitLayer layer) {
  if (!loaded_) {
    return "map is not loaded";
  }
  const std::string error = layer.Bind(map_, tiles_);
  if (!error.empty()) {
    return error;
  }
  layer.on = true;
  units_ = std::move(layer);
  bounds_ = base_bounds_;
  units_.GrowBounds(bounds_.min_x, bounds_.min_y, bounds_.max_x, bounds_.max_y);
  return {};
}

UnitTiming MapRenderer::PlayTiming() const {
  if (units_.on) {
    return units_.timing();
  }
  return PlaceholderTiming();
}

void MapRenderer::ApplyPoses(const std::vector<UnitPose>& poses) {
  if (!loaded_) {
    return;
  }
  for (const UnitPose& pose : poses) {
    if (pose.slot < 0 || pose.slot >= static_cast<int>(map_.units.size())) {
      continue;
    }
    MapUnit& unit = map_.units[static_cast<size_t>(pose.slot)];
    int x = pose.world_x;
    int y = pose.world_y;
    if (x < 0) {
      x = 0;
    }
    if (y < 0) {
      y = 0;
    }
    if (x > 65535) {
      x = 65535;
    }
    if (y > 65535) {
      y = 65535;
    }
    unit.x = static_cast<uint16_t>(x);
    unit.y = static_cast<uint16_t>(y);
    unit.facing = static_cast<uint8_t>(pose.facing & 7);
    unit.frame = static_cast<uint8_t>(pose.frame & 7);
    unit.state = static_cast<uint8_t>(pose.state);
    unit.running = pose.running ? 1 : 0;
    unit.selected = pose.selected ? 1 : 0;
  }
  if (units_.on) {
    units_.ApplyPoses(poses, tiles_, map_);
  }
}

PathBenchStats MapRenderer::PathBench(int units) const { return BenchPaths(map_, tiles_, units); }

std::string MapRenderer::Load(MissionMap map, Tileset tiles, Palette palette, const LightMap* light, const GameLt* lut,
                              const GameTr* gametr) {
  loaded_ = false;
  has_light_ = false;
  has_lut_ = false;
  has_gametr_ = false;
  units_ = {};
  cache_a_.clear();
  cache_b_.clear();
  if (tiles.defs.size() != static_cast<size_t>(kTileDefs)) {
    return "tileset does not have 1024 definitions";
  }
  if (map.night) {
    if (light == nullptr || light->level.size() != static_cast<size_t>(kLightBytes)) {
      return "night map is missing a 40000-byte light map";
    }
    if (lut == nullptr) {
      return "night map is missing gamelt.lut";
    }
    light_ = *light;
    lut_ = *lut;
    has_light_ = true;
    has_lut_ = true;
  }
  if (gametr != nullptr) {
    has_gametr_ = true;
  }
  if (palette.colors.empty()) {
    return "game palette is empty";
  }
  map_ = std::move(map);
  tiles_ = std::move(tiles);
  palette_ = std::move(palette);
  cache_a_.assign(tiles_.images_a.size(), {});
  cache_b_.assign(tiles_.images_b.size(), {});

  bool any = false;
  bounds_ = {};
  auto add = [&](int x0, int y0, int x1, int y1) {
    if (!any) {
      bounds_.min_x = x0;
      bounds_.min_y = y0;
      bounds_.max_x = x1;
      bounds_.max_y = y1;
      any = true;
      return;
    }
    bounds_.min_x = std::min(bounds_.min_x, x0);
    bounds_.min_y = std::min(bounds_.min_y, y0);
    bounds_.max_x = std::max(bounds_.max_x, x1);
    bounds_.max_y = std::max(bounds_.max_y, y1);
  };

  for (int y = 0; y < map_.height; ++y) {
    for (int x = 0; x < map_.width; ++x) {
      const int id = map_.Cell(x, y);
      const TileDef& base = tiles_.defs[static_cast<size_t>(id)];
      const bool anim_100 = (base.flags & 0x100) != 0;
      const bool anim_200 = (base.flags & 0x200) != 0;
      int first = id;
      int last = id;
      if (anim_100 && anim_200) {
        first = id;
        last = id;
      } else if (anim_200) {
        last = id + 6;
      } else if (anim_100) {
        last = id + 1;
      }
      if (last >= kTileDefs) {
        return "map cell " + std::to_string(x) + "," + std::to_string(y) + " animation leaves the tile definitions";
      }
      const int sx = (x - y) * kHalfW;
      const int sy = (x + y) * kHalfH;
      add(sx, sy, sx + kCellW, sy + kCellH);
      for (int def_index = first; def_index <= last; ++def_index) {
        const TileDef& def = tiles_.defs[static_cast<size_t>(def_index)];
        for (int layer_i = 0; layer_i < def.layer_count; ++layer_i) {
          const TileLayer& layer = def.layers[layer_i];
          const int left = sx + layer.xoff;
          const int top = sy - layer.yoff;
          add(left, top, left + layer.width, top + layer.height);
          std::string error;
          if (Image(layer.image, false, layer.width, layer.height, error) == nullptr) {
            return error.empty() ? "tile image could not be decoded" : error;
          }
          error.clear();
          if (Image(layer.image, true, layer.width, layer.height, error) == nullptr) {
            return error.empty() ? "tile image could not be decoded" : error;
          }
          if (map_.night && layer.light == 0) {
            const int row = light_.At(x, y);
            if (row >= kGameltRows) {
              return "light map row " + std::to_string(row) + " at " + std::to_string(x) + "," + std::to_string(y) +
                     " is outside gamelt";
            }
          }
        }
      }
    }
  }
  base_bounds_ = bounds_;
  loaded_ = true;
  return {};
}

MapCamera MapRenderer::SpecCamera() const {
  return MapCamera{static_cast<int>(map_.height) * kHalfW, -(static_cast<int>(map_.height) * kHalfH)};
}

MapCamera MapRenderer::DefaultCamera(int view_w, int view_h) const {
  const MapUnit* focus = nullptr;
  for (const MapUnit& unit : map_.units) {
    if (unit.used && unit.owner == kPlayerOwner && unit.hp > 0 && unit.state < 0x16) {
      focus = &unit;
      break;
    }
  }
  if (focus == nullptr) {
    for (const MapUnit& unit : map_.units) {
      if (unit.used && unit.hp > 0 && unit.state < 0x16) {
        focus = &unit;
        break;
      }
    }
  }
  if (focus == nullptr || view_w < 1 || view_h < 1) {
    return Clamp(SpecCamera(), view_w, view_h);
  }
  const UnitPlace place = PlaceUnit(focus->x, focus->y, 0);
  const int cx = place.left + (kSelectX0 + kSelectX1) / 2;
  const int cy = place.top + (kSelectY0 + kSelectY1) / 2;
  return Clamp(MapCamera{cx - view_w / 2, cy - view_h / 2}, view_w, view_h);
}

MapCamera MapRenderer::Clamp(MapCamera camera, int view_w, int view_h) const {
  if (view_w < 1) {
    view_w = 1;
  }
  if (view_h < 1) {
    view_h = 1;
  }
  int hi_x = bounds_.max_x - view_w;
  int hi_y = bounds_.max_y - view_h;
  if (hi_x < bounds_.min_x) {
    hi_x = bounds_.min_x;
  }
  if (hi_y < bounds_.min_y) {
    hi_y = bounds_.min_y;
  }
  camera.x = std::clamp(camera.x, bounds_.min_x, hi_x);
  camera.y = std::clamp(camera.y, bounds_.min_y, hi_y);
  return camera;
}

int MapRenderer::ShownDef(int x, int y, int64_t time_ms, std::string& error) const {
  const int id = map_.Cell(x, y);
  const TileDef& def = tiles_.defs[static_cast<size_t>(id)];
  const bool anim_100 = (def.flags & 0x100) != 0;
  const bool anim_200 = (def.flags & 0x200) != 0;
  if (anim_100 && anim_200) {
    return id;
  }
  if (time_ms < 0) {
    time_ms = 0;
  }
  if (anim_200) {
    const int step = static_cast<int>((time_ms / 180) % 7);
    const int shown = id + step;
    if (shown >= kTileDefs) {
      error = "animated tile leaves the tile definitions";
      return -1;
    }
    return shown;
  }
  if (anim_100) {
    // decoder reading of cti.md: step (t/160) mod 40 == 0 keeps id, otherwise id+1.
    const int step = static_cast<int>((time_ms / 160) % 40);
    if (step == 0) {
      return id;
    }
    if (id + 1 >= kTileDefs) {
      error = "animated tile leaves the tile definitions";
      return -1;
    }
    return id + 1;
  }
  return id;
}

bool MapRenderer::RoofHidden(int x, int y) const {
  const TileDef& def = tiles_.defs[static_cast<size_t>(map_.Cell(x, y))];
  if ((def.flags & 0x04) == 0) {
    return false;
  }
  for (const CellRect& roof : map_.roofs) {
    if (x < roof.x0 || x > roof.x1 || y < roof.y0 || y > roof.y1) {
      continue;
    }
    for (const MapUnit& unit : map_.units) {
      if (!unit.used || unit.owner != 0 || unit.hp <= 0) {
        continue;
      }
      const int ux = static_cast<int>(unit.x / 33);
      const int uy = static_cast<int>(unit.y / 33);
      if (ux < roof.x0 || ux > roof.x1 || uy < roof.y0 || uy > roof.y1) {
        continue;
      }
      return true;
    }
  }
  return false;
}

const Frame* MapRenderer::Image(int index, bool dark, int width, int height, std::string& error) const {
  const std::vector<TileImage>& images = dark ? tiles_.images_b : tiles_.images_a;
  std::vector<CachedImage>& cache = dark ? cache_b_ : cache_a_;
  if (index < 0 || static_cast<size_t>(index) >= images.size()) {
    error = "tile image " + std::to_string(index) + " is outside the image set";
    return nullptr;
  }
  CachedImage& slot = cache[static_cast<size_t>(index)];
  if (slot.ready && (slot.width != width || slot.height != height)) {
    error = "tile image " + std::to_string(index) + " is " + std::to_string(slot.width) + "x" +
            std::to_string(slot.height) + " and " + std::to_string(width) + "x" + std::to_string(height);
    return nullptr;
  }
  if (!slot.ready) {
    const TileImage& image = images[static_cast<size_t>(index)];
    slot.width = width;
    slot.height = height;
    if (image.body.empty()) {
      slot.empty = true;
      slot.frame.empty = true;
      slot.ready = true;
    } else {
      auto decoded = DecodeRleFrame(image.body.data(), image.body.size(), height, width);
      if (!decoded) {
        error = "tile image " + std::to_string(index) + ": " + decoded.error;
        return nullptr;
      }
      slot.frame = std::move(decoded.value);
      slot.ready = true;
    }
  }
  return &slot.frame;
}

HoverCell MapRenderer::Hit(int world_x, int world_y, int64_t time_ms) const {
  HoverCell hover;
  int best = -1;
  for (int y = 0; y < map_.height; ++y) {
    for (int x = 0; x < map_.width; ++x) {
      if (!DiamondContains(x, y, world_x, world_y)) {
        continue;
      }
      const int rank = (x + y) * (kMapGrid + 1) + x;
      if (rank < best) {
        continue;
      }
      std::string error;
      const int shown = ShownDef(x, y, time_ms, error);
      if (shown < 0) {
        continue;
      }
      const TileDef& def = tiles_.defs[static_cast<size_t>(shown)];
      hover.on = true;
      hover.x = x;
      hover.y = y;
      hover.def = shown;
      hover.flags = def.flags;
      hover.z = def.z;
      best = rank;
    }
  }
  return hover;
}

std::string MapRenderer::Paint(uint8_t* pixels, int dest_w, int dest_h, int origin_x, int origin_y, int scale,
                               int64_t time_ms) const {
  if (scale < 1) {
    scale = 1;
  }
  const size_t count = static_cast<size_t>(dest_w) * static_cast<size_t>(dest_h);
  const uint32_t clear = static_cast<uint32_t>(kClear.r) | (static_cast<uint32_t>(kClear.g) << 8) |
                         (static_cast<uint32_t>(kClear.b) << 16) | 0xff000000u;
  auto* clear_px = reinterpret_cast<uint32_t*>(pixels);
  for (size_t i = 0; i < count; ++i) {
    clear_px[i] = clear;
  }
  if (!loaded_ || map_.width == 0 || map_.height == 0) {
    return {};
  }
  const int view_w = dest_w * scale;
  const int view_h = dest_h * scale;
  for (int pass = 0; pass <= 5; ++pass) {
    const int rows = map_.width + map_.height - 1;
    for (int sum = 0; sum < rows; ++sum) {
      const int x0 = std::max(0, sum - (map_.height - 1));
      const int x1 = std::min(map_.width - 1, sum);
      for (int x = x0; x <= x1; ++x) {
        const int y = sum - x;
        if (pass == 4 && RoofHidden(x, y)) {
          continue;
        }
        std::string error;
        const int shown = ShownDef(x, y, time_ms, error);
        if (shown < 0) {
          return error;
        }
        const TileDef& def = tiles_.defs[static_cast<size_t>(shown)];
        const int sx = (x - y) * kHalfW;
        const int sy = (x + y) * kHalfH;
        if (pass == 1 && units_.on) {
          // docs/formats/map.md: in pass 1, units are queued before the cell's pass-1 layers,
          // so a wall in the same cell covers a unit standing in it.
          const std::string unit_error =
              units_.PaintCell(pixels, dest_w, dest_h, origin_x, origin_y, scale, x, y, def.z, time_ms, palette_);
          if (!unit_error.empty()) {
            return unit_error;
          }
        }
        for (int layer_i = 0; layer_i < def.layer_count; ++layer_i) {
          const TileLayer& layer = def.layers[layer_i];
          if (layer.pass < pass) {
            continue;
          }
          if (layer.pass > pass) {
            break;
          }
          bool dark = false;
          const uint8_t* remap = nullptr;
          if (map_.night) {
            if (layer.light == 3) {
              continue;
            }
            if (layer.light == 2) {
              // decoder answer 2026-12-07, spec PR pending: light mode 2 draws set B.
              dark = true;
            } else if (layer.light == 0) {
              const int row = light_.At(x, y);
              if (row < 0 || row >= kGameltRows) {
                return "light map row " + std::to_string(row) + " is outside gamelt";
              }
              remap = lut_.Row(row);
            }
          }
          const int left = sx + layer.xoff;
          const int top = sy - layer.yoff;
          if (left >= origin_x + view_w || top >= origin_y + view_h || left + layer.width <= origin_x ||
              top + layer.height <= origin_y) {
            continue;
          }
          const Frame* frame = Image(layer.image, dark, layer.width, layer.height, error);
          if (frame == nullptr) {
            return error.empty() ? "tile image could not be decoded" : error;
          }
          if (frame->empty || frame->width <= 0 || frame->height <= 0) {
            continue;
          }
          const Color* colors = palette_.colors.data();
          const size_t color_count = palette_.colors.size();
          if (scale == 1) {
            const int x0 = std::max(0, origin_x - left);
            const int y0 = std::max(0, origin_y - top);
            const int x1 = std::min(frame->width, origin_x + dest_w - left);
            const int y1 = std::min(frame->height, origin_y + dest_h - top);
            for (int py = y0; py < y1; ++py) {
              const int16_t* src = frame->pixels.data() + static_cast<size_t>(py * frame->width);
              uint8_t* dst = pixels + (static_cast<size_t>(top + py - origin_y) * static_cast<size_t>(dest_w) +
                                       static_cast<size_t>(left + x0 - origin_x)) *
                                          4;
              for (int px = x0; px < x1; ++px) {
                const int16_t sample = src[px];
                if (sample < 0) {
                  dst += 4;
                  continue;
                }
                int index = sample;
                if (remap != nullptr) {
                  if (index > 255) {
                    return "tile palette index is outside 0..255";
                  }
                  index = remap[index];
                }
                if (index < 0 || static_cast<size_t>(index) >= color_count) {
                  return "tile palette index " + std::to_string(index) + " is outside the game palette";
                }
                const Color color = colors[static_cast<size_t>(index)];
                dst[0] = color.r;
                dst[1] = color.g;
                dst[2] = color.b;
                dst[3] = 255;
                dst += 4;
              }
            }
            continue;
          }
          for (int py = 0; py < frame->height; ++py) {
            for (int px = 0; px < frame->width; ++px) {
              const int16_t sample = frame->pixels[static_cast<size_t>(py * frame->width + px)];
              if (sample < 0) {
                continue;
              }
              int index = sample;
              if (remap != nullptr) {
                if (index > 255) {
                  return "tile palette index is outside 0..255";
                }
                index = remap[index];
              }
              if (index < 0 || static_cast<size_t>(index) >= color_count) {
                return "tile palette index " + std::to_string(index) + " is outside the game palette";
              }
              const int world_x = left + px;
              const int world_y = top + py;
              const int rel_x = world_x - origin_x;
              const int rel_y = world_y - origin_y;
              if (rel_x < 0 || rel_y < 0 || (rel_x % scale) != 0 || (rel_y % scale) != 0) {
                continue;
              }
              const int dx = FloorDiv(rel_x, scale);
              const int dy = FloorDiv(rel_y, scale);
              if (dx < 0 || dy < 0 || dx >= dest_w || dy >= dest_h) {
                continue;
              }
              const Color color = colors[static_cast<size_t>(index)];
              uint8_t* out = pixels + (static_cast<size_t>(dy) * static_cast<size_t>(dest_w) + static_cast<size_t>(dx)) * 4;
              out[0] = color.r;
              out[1] = color.g;
              out[2] = color.b;
              out[3] = 255;
            }
          }
        }
      }
    }
  }
  return {};
}

std::string MapRenderer::Draw(Framebuffer& fb, MapCamera camera, int64_t time_ms) const {
  return Paint(fb.pixels(), fb.width(), fb.height(), camera.x, camera.y, 1, time_ms);
}

Result<MapImage> MapRenderer::Overview(int scale_down, int max_side, int64_t time_ms) const {
  if (max_side < 1) {
    max_side = kOverviewCap;
  }
  const int span_x = std::max(0, bounds_.max_x - bounds_.min_x);
  const int span_y = std::max(0, bounds_.max_y - bounds_.min_y);
  int scale = scale_down;
  if (scale < 1) {
    scale = 1;
    while (scale < 128) {
      const int w = std::max(1, span_x / scale);
      const int h = std::max(1, span_y / scale);
      if (w <= max_side && h <= max_side && static_cast<long long>(w) * h <= static_cast<long long>(max_side) * max_side) {
        break;
      }
      ++scale;
    }
  }
  MapImage image;
  image.width = std::max(1, span_x / scale);
  image.height = std::max(1, span_y / scale);
  if (image.width > kOverviewHard || image.height > kOverviewHard ||
      static_cast<long long>(image.width) * image.height > static_cast<long long>(kOverviewCap) * kOverviewCap) {
    return Result<MapImage>::Fail("overview is " + std::to_string(image.width) + "x" + std::to_string(image.height) +
                                 " at scale " + std::to_string(scale) + "; pass a larger --overview-scale");
  }
  image.pixels.assign(static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4, 0);
  const std::string error =
      Paint(image.pixels.data(), image.width, image.height, bounds_.min_x, bounds_.min_y, scale, time_ms);
  if (!error.empty()) {
    return Result<MapImage>::Fail(error);
  }
  return Result<MapImage>::Success(std::move(image));
}

std::string MapRenderer::Bench(int frames, int view_w, int view_h, BenchStats& stats) const {
  if (frames < 1) {
    return "bench frame count must be positive";
  }
  if (view_w < 1 || view_h < 1) {
    return "bench view is empty";
  }
  Framebuffer fb(view_w, view_h);
  const MapCamera lo = Clamp(MapCamera{bounds_.min_x, bounds_.min_y}, view_w, view_h);
  const MapCamera hi = Clamp(MapCamera{bounds_.max_x, bounds_.max_y}, view_w, view_h);
  std::vector<double> samples;
  samples.reserve(static_cast<size_t>(frames));
  for (int i = 0; i < frames; ++i) {
    const double t = frames == 1 ? 0.0 : static_cast<double>(i) / static_cast<double>(frames - 1);
    MapCamera camera;
    camera.x = lo.x + static_cast<int>(std::llround((static_cast<double>(hi.x - lo.x) * t)));
    camera.y = lo.y + static_cast<int>(std::llround((static_cast<double>(hi.y - lo.y) * t)));
    const auto start = std::chrono::steady_clock::now();
    const std::string error = Draw(fb, camera, static_cast<int64_t>(i) * 16);
    const auto stop = std::chrono::steady_clock::now();
    if (!error.empty()) {
      return error;
    }
    samples.push_back(std::chrono::duration<double, std::milli>(stop - start).count());
  }
  double sum = 0;
  for (double sample : samples) {
    sum += sample;
  }
  std::sort(samples.begin(), samples.end());
  int index = static_cast<int>(std::ceil(samples.size() * 0.95)) - 1;
  if (index < 0) {
    index = 0;
  }
  if (index >= static_cast<int>(samples.size())) {
    index = static_cast<int>(samples.size()) - 1;
  }
  stats.frames = frames;
  stats.avg_ms = sum / static_cast<double>(frames);
  stats.p95_ms = samples[static_cast<size_t>(index)];
  return {};
}

std::string LoadMapFiles(MapRenderer& renderer, const std::string& map_path, const std::string& data_root,
                        UnitRequest units) {
  std::string path = map_path;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec) || ec) {
    if (data_root.empty()) {
      return "map file not found: " + map_path;
    }
    const ResolvedPath resolved = ResolveDataFile(data_root, map_path);
    if (!resolved.error.empty()) {
      return "map file not found: " + map_path;
    }
    path = resolved.path;
  }
  const FileBytes map_bytes = ReadFileBytes(path);
  if (!map_bytes.error.empty()) {
    return map_bytes.error;
  }
  auto map = ParseMap(map_bytes.bytes.data(), map_bytes.bytes.size());
  if (!map) {
    return map.error;
  }
  auto tileset_name = TilesetFileName(map.value.tileset);
  if (!tileset_name) {
    return tileset_name.error;
  }
  const std::string map_dir = std::filesystem::path(path).parent_path().string();
  const std::string cti_path = FindNamed(map_dir, tileset_name.value, data_root);
  if (cti_path.empty()) {
    return "tileset not found: " + tileset_name.value;
  }
  const FileBytes cti_bytes = ReadFileBytes(cti_path);
  if (!cti_bytes.error.empty()) {
    return cti_bytes.error;
  }
  auto tiles = ParseCti(cti_bytes.bytes.data(), cti_bytes.bytes.size());
  if (!tiles) {
    return tiles.error;
  }
  auto palette = LoadGamePalette(map_dir, data_root);
  if (!palette) {
    return palette.error;
  }

  LightMap light_store;
  const LightMap* light = nullptr;
  GameLt lut_store;
  const GameLt* lut = nullptr;
  GameTr tr_store;
  const GameTr* gametr = nullptr;
  if (map.value.night) {
    auto lmp_name = LightMapFileName(path);
    if (!lmp_name) {
      return lmp_name.error;
    }
    const std::string lmp_path = FindNamed(map_dir, lmp_name.value, data_root);
    if (lmp_path.empty()) {
      return "light map not found: " + lmp_name.value;
    }
    const FileBytes lmp_bytes = ReadFileBytes(lmp_path);
    if (!lmp_bytes.error.empty()) {
      return lmp_bytes.error;
    }
    auto parsed_lmp = ParseLmp(lmp_bytes.bytes.data(), lmp_bytes.bytes.size());
    if (!parsed_lmp) {
      return parsed_lmp.error;
    }
    light_store = std::move(parsed_lmp.value);
    light = &light_store;
    const std::string lut_path = FindNamed(map_dir, "gamelt.lut", data_root);
    if (lut_path.empty()) {
      return "gamelt.lut not found";
    }
    const FileBytes lut_bytes = ReadFileBytes(lut_path);
    if (!lut_bytes.error.empty()) {
      return lut_bytes.error;
    }
    auto parsed_lut = ParseGamelt(lut_bytes.bytes.data(), lut_bytes.bytes.size());
    if (!parsed_lut) {
      return parsed_lut.error;
    }
    lut_store = std::move(parsed_lut.value);
    lut = &lut_store;
  }
  const std::string tr_path = FindNamed(map_dir, "gametr.lut", data_root);
  if (!tr_path.empty()) {
    const FileBytes tr_bytes = ReadFileBytes(tr_path);
    if (!tr_bytes.error.empty()) {
      return tr_bytes.error;
    }
    auto parsed_tr = ParseGametr(tr_bytes.bytes.data(), tr_bytes.bytes.size());
    if (!parsed_tr) {
      return parsed_tr.error;
    }
    tr_store = std::move(parsed_tr.value);
    gametr = &tr_store;
  }
  const std::string loaded =
      renderer.Load(std::move(map.value), std::move(tiles.value), std::move(palette.value), light, lut, gametr);
  if (!loaded.empty() || !units.draw) {
    return loaded;
  }
  UnitLayer layer;
  layer.demo = units.demo;
  const UnitLoad sprites = LoadUnitLayer(layer, map_dir, data_root);
  if (!sprites.error.empty()) {
    return sprites.error;
  }
  if (sprites.missing) {
    if (units.required) {
      return "unit sprites not found: alforno.23, blood.csp, bloodspt.csp, molotov.csp";
    }
    Log("units off: alforno.23, blood.csp, bloodspt.csp or molotov.csp was not found");
    return {};
  }
  const std::string bound = renderer.SetUnitLayer(std::move(layer));
  if (!bound.empty()) {
    return bound;
  }
  Log("units " + std::to_string(renderer.unit_count()) + (units.demo ? " demo" : "") + " timing " +
      renderer.unit_timing());
  return {};
}

std::string MapSession::SetRoot(const std::string& data_dir) {
  names.clear();
  root.clear();
  if (data_dir.empty()) {
    return {};
  }
  const DataRoot resolved = ResolveDataRoot(data_dir);
  if (!resolved.error.empty()) {
    return resolved.error;
  }
  root = resolved.path;
  const DataDirList listed = ListMapFiles(root);
  if (!listed.error.empty()) {
    return listed.error;
  }
  names = listed.files;
  if (list_index >= static_cast<int>(names.size())) {
    list_index = 0;
  }
  return {};
}

void MapSession::PlaceCamera(int view_w, int view_h, bool camera_set, MapCamera camera) {
  const MapCamera spec = renderer_.SpecCamera();
  MapCamera chosen = camera_set ? renderer_.Clamp(camera, view_w, view_h) : renderer_.DefaultCamera(view_w, view_h);
  cam_x = static_cast<float>(chosen.x);
  cam_y = static_cast<float>(chosen.y);
  if (!camera_set) {
    Log("camera spec " + std::to_string(spec.x) + "," + std::to_string(spec.y) + " clamped " +
        std::to_string(chosen.x) + "," + std::to_string(chosen.y));
  }
}

std::string MapSession::OpenPath(const std::string& map_path, int view_w, int view_h, bool camera_set,
                                 MapCamera camera) {
  const std::string error = LoadMapFiles(renderer_, map_path, root, units);
  if (!error.empty()) {
    active = false;
    return error;
  }
  PlaceCamera(view_w, view_h, camera_set, camera);
  active = true;
  listing = false;
  // cpg.md: mp*.map (including mpdthbowl.map) is multiplayer, not a campaign
  // mission. OpenPath does not set gang +0x2c. A skirmish mission calls
  // BeginSkirmish afterwards (docs/rules/skirmish-setup.md section 5).
  std::string base = std::filesystem::path(map_path).filename().string();
  for (char& ch : base) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  const bool multiplayer = base.size() > 5 && base.compare(0, 2, "mp") == 0 && base.compare(base.size() - 4, 4, ".map") == 0;
  play_.Reset(renderer_.map(), renderer_.tiles(), renderer_.PlayTiming(), !multiplayer);
  Log(play_.note());
  Log("map " + std::to_string(renderer_.map().width) + "x" + std::to_string(renderer_.map().height) + " " +
      renderer_.map().tileset + (renderer_.map().night ? " night" : " day") + " \"" + renderer_.map().title + "\"");
  return {};
}

std::string MapSession::OpenListed(int view_w, int view_h) {
  if (names.empty() || list_index < 0 || list_index >= static_cast<int>(names.size())) {
    return "no maps";
  }
  return OpenPath(names[static_cast<size_t>(list_index)], view_w, view_h, false, {});
}

void MapSession::Close() { active = false; }

void MapSession::Scroll(float dx, float dy, float cursor_x, float cursor_y, int view_w, int view_h, float dt,
                        float speed) {
  if (!renderer_.loaded() || view_w < 1 || view_h < 1) {
    return;
  }
  float edge_x = 0.f;
  float edge_y = 0.f;
  if (cursor_x < kEdgeMargin) {
    edge_x = -((kEdgeMargin - cursor_x) / kEdgeMargin);
  } else if (cursor_x > static_cast<float>(view_w - 1) - kEdgeMargin) {
    edge_x = (cursor_x - (static_cast<float>(view_w - 1) - kEdgeMargin)) / kEdgeMargin;
  }
  if (cursor_y < kEdgeMargin) {
    edge_y = -((kEdgeMargin - cursor_y) / kEdgeMargin);
  } else if (cursor_y > static_cast<float>(view_h - 1) - kEdgeMargin) {
    edge_y = (cursor_y - (static_cast<float>(view_h - 1) - kEdgeMargin)) / kEdgeMargin;
  }
  cam_x += dx + edge_x * speed * dt;
  cam_y += dy + edge_y * speed * dt;
  const MapCamera lo = renderer_.Clamp(MapCamera{renderer_.bounds().min_x, renderer_.bounds().min_y}, view_w, view_h);
  const MapCamera hi = renderer_.Clamp(MapCamera{renderer_.bounds().max_x, renderer_.bounds().max_y}, view_w, view_h);
  cam_x = std::clamp(cam_x, static_cast<float>(lo.x), static_cast<float>(hi.x));
  cam_y = std::clamp(cam_y, static_cast<float>(lo.y), static_cast<float>(hi.y));
}

std::string MapSession::Draw(Framebuffer& fb, double fps, double render_ms, int cursor_x, int cursor_y,
                             int64_t time_ms, bool chrome, bool box, int box_x0, int box_y0, int box_x1,
                             int box_y1) const {
  if (!renderer_.loaded()) {
    return {};
  }
  MapCamera camera;
  camera.x = static_cast<int>(std::floor(cam_x));
  camera.y = static_cast<int>(std::floor(cam_y));
  const std::string error = renderer_.Draw(fb, camera, time_ms);
  if (!error.empty()) {
    DrawText(fb, 8, 8, error, kBad, 1);
    return error;
  }
  DrawPathMarks(fb, camera.x, camera.y, play_.marks());
  play_.DrawShots(fb, camera.x, camera.y);
  play_.DrawHud(fb);
  if (box) {
    fb.StrokeRect(box_x0, box_y0, box_x1 - box_x0, box_y1 - box_y0, kFocus, 1);
  }
  Crosshair(fb, cursor_x, cursor_y);
  if (!chrome && !debug) {
    return {};
  }
  if (chrome && show_fps) {
    char status[80];
    std::snprintf(status, sizeof status, "FPS %.1f  %.1fMS", fps, render_ms);
    const int width = TextWidth(status, 1) + 6;
    fb.FillRect(0, 0, width, 9, kClear);
    DrawText(fb, 2, 1, status, kInk, 1);
  }
  if (debug) {
    const int world_x = camera.x + cursor_x;
    const int world_y = camera.y + cursor_y;
    const HoverCell hover = renderer_.Hit(world_x, world_y, time_ms);
    std::string line = "OFF MAP";
    std::string extra;
    if (hover.on) {
      line = "CELL " + std::to_string(hover.x) + " " + std::to_string(hover.y) + " DEF " + std::to_string(hover.def) +
             " FLAGS " + Hex4(hover.flags) + " Z " + std::to_string(hover.z);
      if ((hover.flags & 0x21) == 0x21) {
        extra = "BLOCKED";
      }
      if ((hover.flags & 0x04) != 0) {
        if (!extra.empty()) {
          extra += " ";
        }
        extra += "INTERIOR";
      }
    }
    const int y = fb.height() - (extra.empty() ? 10 : 18);
    const int width = std::max(TextWidth(line, 1), extra.empty() ? 0 : TextWidth(extra, 1)) + 6;
    fb.FillRect(0, y - 1, width, extra.empty() ? 10 : 18, kPanel);
    DrawText(fb, 2, y, line, kInk, 1);
    if (!extra.empty()) {
      DrawText(fb, 2, y + 8, extra, kFocus, 1);
    }
  }
  return {};
}

void MapSession::PlayClick(int world_x, int world_y, bool add) { play_.Click(world_x, world_y, add); }

void MapSession::PlayBox(int x0, int y0, int x1, int y1, bool add) { play_.Box(x0, y0, x1, y1, add); }

void MapSession::PlayDeselect() { play_.Deselect(); }

bool MapSession::PlayOrderAt(int world_x, int world_y, bool queue, int64_t time_ms) {
  const HoverCell hover = renderer_.Hit(world_x, world_y, time_ms);
  if (!hover.on) {
    return false;
  }
  return play_.Order(hover.x, hover.y, queue);
}

void MapSession::PlayStop() { play_.Stop(); }

int MapSession::PlayCycle(int dir, int view_w, int view_h) {
  const int slot = play_.Cycle(dir);
  if (slot < 0 || view_w < 1 || view_h < 1) {
    return slot;
  }
  const UnitPlace place = PlaceUnit(play_.world_x(slot), play_.world_y(slot), 0);
  const int cx = place.left + (kSelectX0 + kSelectX1) / 2;
  const int cy = place.top + (kSelectY0 + kSelectY1) / 2;
  cam_x = static_cast<float>(cx - view_w / 2);
  cam_y = static_cast<float>(cy - view_h / 2);
  const MapCamera lo = renderer_.Clamp(MapCamera{renderer_.bounds().min_x, renderer_.bounds().min_y}, view_w, view_h);
  const MapCamera hi = renderer_.Clamp(MapCamera{renderer_.bounds().max_x, renderer_.bounds().max_y}, view_w, view_h);
  cam_x = std::clamp(cam_x, static_cast<float>(lo.x), static_cast<float>(hi.x));
  cam_y = std::clamp(cam_y, static_cast<float>(lo.y), static_cast<float>(hi.y));
  return slot;
}

void MapSession::PlayGroup(int which, bool assign) { play_.Group(which, assign); }

void MapSession::PlayTick(int64_t dt_ms) {
  if (!active || units.demo) {
    return;
  }
  play_.Tick(dt_ms);
  renderer_.ApplyPoses(play_.Poses());
}

FightBenchStats MapSession::CombatBench(int ticks) {
  FightBenchStats stats;
  if (!active || ticks < 1) {
    return stats;
  }
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < ticks; ++i) {
    play_.Tick(kSimTickMs);
  }
  renderer_.ApplyPoses(play_.Poses());
  stats.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  stats.ticks = ticks;
  stats.ai = play_.computer_gangs();
  return stats;
}

void DrawMapList(Framebuffer& fb, const std::vector<std::string>& names, int index) {
  constexpr int kListW = 360;
  constexpr int kVisible = 12;
  constexpr int kRow = 16;
  constexpr int kTop = 28;
  const int rows = names.empty() ? 1 : std::min(kVisible, static_cast<int>(names.size()));
  const int height = kTop + rows * kRow + 12;
  const int x = (fb.width() - kListW) / 2;
  const int y = (fb.height() - height) / 2;
  fb.FillRect(x, y, kListW, height, kPanel);
  fb.StrokeRect(x, y, kListW, height, kFocus, 2);
  DrawText(fb, x + 12, y + 8, "MAPS", kInk, 2);
  if (names.empty()) {
    DrawText(fb, x + 12, y + kTop, "NO MAPS", kInk, 1);
    return;
  }
  int first = 0;
  if (static_cast<int>(names.size()) > kVisible) {
    first = index - kVisible / 2;
    if (first < 0) {
      first = 0;
    }
    if (first > static_cast<int>(names.size()) - kVisible) {
      first = static_cast<int>(names.size()) - kVisible;
    }
  }
  for (int row = 0; row < rows; ++row) {
    const int item = first + row;
    const int iy = y + kTop + row * kRow;
    std::string label = names[static_cast<size_t>(item)];
    for (char& ch : label) {
      if (ch >= 'a' && ch <= 'z') {
        ch = static_cast<char>(ch - 'a' + 'A');
      }
    }
    if (item == index) {
      fb.FillRect(x + 8, iy - 2, kListW - 16, 14, kFocus);
      DrawText(fb, x + 12, iy, label, Color{20, 16, 8, 255}, 1);
    } else {
      DrawText(fb, x + 12, iy, label, kInk, 1);
    }
  }
}

} // namespace bd
