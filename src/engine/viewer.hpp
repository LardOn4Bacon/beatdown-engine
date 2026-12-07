#pragma once

#include "engine/framebuffer.hpp"
#include "engine/palette.hpp"
#include "engine/result.hpp"
#include "engine/rle.hpp"
#include "engine/sprites.hpp"

#include <string>
#include <variant>
#include <vector>

namespace bd {

struct ViewerInput {
  int file_dir = 0;
  int sprite_dir = 0;
  int frame_dir = 0;
  int palette_dir = 0;
  bool toggle_play = false;
  bool fast = false;
  float dt = 0.f;
};

struct SpritePlacement {
  int x = 0;
  int y = 0;
  int scale = 1;
  int width = 0;
  int height = 0;
  bool visible = false;
};

struct RgbaImage {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> pixels;
};

// Palette strip and sprite browser. The shell feeds controller and keyboard actions.
class Viewer {
 public:
  bool open = false;

  // Resolve the data directory and load palettes plus the sprite file list.
  std::string SetData(const std::string& data_dir);

  // `sprite` is relative to the payload, or a path that already exists.
  // `flat_frame` is the file-order index used by --frame. Strict mode returns decode errors.
  std::string Select(const std::string& sprite, int flat_frame, bool flat_set, bool strict);

  void Handle(const ViewerInput& input);
  void Draw(Framebuffer& fb) const;
  Result<RgbaImage> RenderSheet(int max_frames) const;
  SpritePlacement Placement(int fb_width, int fb_height) const;

  int file_index() const { return file_index_; }
  int file_count() const { return static_cast<int>(files_.size()); }
  int sprite_index() const { return sprite_index_; }
  int sprite_count() const;
  int frame_index() const { return frame_index_; }
  int frame_count() const;
  int palette_index() const { return palette_index_; }
  int palette_count() const { return static_cast<int>(palettes_.size()); }
  bool playing() const { return playing_; }
  const std::string& error() const { return error_; }
  const std::vector<std::string>& notes() const { return notes_; }
  std::string file_name() const;
  const Palette* palette() const;
  Result<Frame> CurrentFrame() const;

 private:
  struct FileRef {
    std::string name;
    std::string path;
  };
  struct NamedPalette {
    Palette palette;
    std::string label;
    bool from_entry4 = false;
  };
  struct Raster {
    int width = 0;
    int height = 0;
    bool empty = false;
    bool has_embedded = false;
    Palette embedded;
    std::vector<int16_t> pixels;
    std::string note;
    std::string error;
  };
  enum class Kind { None, Csp, Banks, Archive };

  std::string LoadCurrent();
  void LoadPalettes();
  void RefreshPalette();
  bool MapFlat(int flat);
  int FlatCount() const;
  int FlatIndex() const;
  Raster RasterAtFlat(int flat) const;
  Raster CurrentRaster() const;
  const Palette* DrawPalette(const Raster& raster) const;
  bool HasGamePalette() const;
  int FindPalette(const Palette& palette) const;
  void ConsiderPalette(const Palette& palette, int entry);

  std::string root_;
  std::vector<FileRef> files_;
  std::vector<NamedPalette> palettes_;
  std::vector<std::string> notes_;
  int fixed_w_ = 0;
  int fixed_h_ = 0;
  int file_index_ = 0;
  int sprite_index_ = 0;
  int frame_index_ = 0;
  int palette_index_ = 0;
  int default_palette_ = 0;
  bool palette_picked_ = false;
  bool playing_ = false;
  float anim_ = 0.f;
  std::string error_;
  Kind kind_ = Kind::None;
  std::variant<std::monostate, CspFile, BankContainer, ArchiveFile> data_;
};

} // namespace bd
