#include "engine/viewer.hpp"

#include "engine/datadir.hpp"
#include "engine/font.hpp"

#include <algorithm>
#include <filesystem>
#include <string>

namespace bd {
namespace {

constexpr int kHeaderH = 40;
constexpr int kStripH = 8;
constexpr int kFooterH = 18;
constexpr int kMargin = 8;
constexpr int kFastSkip = 10;
constexpr float kAnimStep = 0.125f;
constexpr int kMaxSheetPixels = 16 * 1024 * 1024;

constexpr Color kBg{26, 26, 26, 255};
constexpr Color kBar{20, 24, 28, 255};
constexpr Color kInk{232, 224, 208, 255};
constexpr Color kBad{220, 80, 70, 255};
constexpr Color kCheckA{32, 32, 36, 255};
constexpr Color kCheckB{54, 54, 60, 255};
constexpr Color kSheetBg{40, 40, 40, 255};
constexpr Color kSheetClear{255, 0, 255, 255};

int Wrap(int index, int delta, int count) {
  if (count <= 0) {
    return 0;
  }
  const long long sum = static_cast<long long>(index) + delta;
  const long long mod = sum % count;
  return static_cast<int>(mod < 0 ? mod + count : mod);
}

std::string Fit(std::string text, int max_px) {
  while (text.size() > 1 && TextWidth(text, 1) > max_px) {
    text.erase(text.begin());
  }
  return text;
}

std::string Canonical(const std::string& path) {
  std::error_code ec;
  const std::filesystem::path canon = std::filesystem::weakly_canonical(path, ec);
  if (ec) {
    return path;
  }
  return canon.string();
}

bool AsciiExt(const std::filesystem::path& path, const char* ext) {
  const std::string got = path.extension().string();
  std::string lower = got;
  for (char& ch : lower) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  return lower == ext;
}

Color Lookup(const Palette& palette, int16_t index) {
  if (index < 0 || static_cast<size_t>(index) >= palette.colors.size()) {
    return kSheetClear;
  }
  return palette.colors[static_cast<size_t>(index)];
}

void PutPixel(RgbaImage& image, int x, int y, Color color) {
  if (x < 0 || y < 0 || x >= image.width || y >= image.height) {
    return;
  }
  uint8_t* p = image.pixels.data() + (static_cast<size_t>(y) * static_cast<size_t>(image.width) + static_cast<size_t>(x)) * 4;
  p[0] = color.r;
  p[1] = color.g;
  p[2] = color.b;
  p[3] = color.a;
}

void SplitBankSprite(int sprite, int& bank, int& slot, int& dir, int& layer) {
  layer = sprite % kBankLayers;
  int rest = sprite / kBankLayers;
  dir = rest % kBankDirs;
  rest /= kBankDirs;
  slot = rest % kBankSlots;
  bank = rest / kBankSlots;
}

int BankFlat(int sprite, int frame) {
  int bank = 0;
  int slot = 0;
  int dir = 0;
  int layer = 0;
  SplitBankSprite(sprite, bank, slot, dir, layer);
  return bank * kBankRecordCount + BankRecordIndex(slot, dir, frame, layer);
}

} // namespace

std::string Viewer::SetData(const std::string& data_dir) {
  files_.clear();
  kind_ = Kind::None;
  data_ = std::monostate{};
  error_.clear();
  file_index_ = 0;
  sprite_index_ = 0;
  frame_index_ = 0;
  playing_ = false;
  anim_ = 0.f;
  const DataRoot root = ResolveDataRoot(data_dir);
  if (!root.error.empty()) {
    root_.clear();
    LoadPalettes();
    return root.error;
  }
  root_ = root.path;
  const DataDirList listed = ListSpriteFiles(root_);
  if (!listed.error.empty()) {
    LoadPalettes();
    return listed.error;
  }
  for (const std::string& name : listed.files) {
    const ResolvedPath resolved = ResolveDataFile(root_, name);
    if (!resolved.error.empty()) {
      continue;
    }
    files_.push_back(FileRef{name, resolved.path});
  }
  LoadPalettes();
  if (files_.empty()) {
    error_ = "no sprite files";
    return {};
  }
  const std::string loaded = LoadCurrent();
  if (!loaded.empty()) {
    error_ = loaded;
  }
  return {};
}

std::string Viewer::Select(const std::string& sprite, int flat_frame, bool flat_set, bool strict) {
  if (!sprite.empty()) {
    std::string path;
    if (!root_.empty()) {
      const ResolvedPath resolved = ResolveDataFile(root_, sprite);
      if (resolved.error.empty()) {
        path = Canonical(resolved.path);
      }
    }
    std::error_code ec;
    if (path.empty() && std::filesystem::is_regular_file(sprite, ec) && !ec) {
      path = Canonical(sprite);
    }
    if (path.empty()) {
      return "sprite file not found: " + sprite;
    }
    int found = -1;
    for (int i = 0; i < static_cast<int>(files_.size()); ++i) {
      if (Canonical(files_[static_cast<size_t>(i)].path) == path) {
        found = i;
        break;
      }
    }
    if (found < 0) {
      files_.push_back(FileRef{sprite, path});
      found = static_cast<int>(files_.size()) - 1;
    }
    file_index_ = found;
  } else if (files_.empty()) {
    error_ = "no sprite files";
    if (strict) {
      return error_;
    }
    return {};
  }

  const std::string loaded = LoadCurrent();
  if (!loaded.empty()) {
    error_ = loaded;
    if (strict) {
      return loaded;
    }
  } else {
    error_.clear();
  }

  if (!flat_set) {
    sprite_index_ = 0;
    frame_index_ = 0;
  } else if (!MapFlat(flat_frame)) {
    return "frame " + std::to_string(flat_frame) + " is out of range";
  }
  if (sprite_count() > 0 && sprite_index_ >= sprite_count()) {
    sprite_index_ = 0;
  }
  if (frame_count() > 0 && frame_index_ >= frame_count()) {
    frame_index_ = 0;
  }
  RefreshPalette();
  if (strict && (kind_ == Kind::Csp || kind_ == Kind::Banks) && !HasGamePalette()) {
    return "game palette is BEATDOWN.DAT entry 4";
  }
  if (strict && error_.empty()) {
    const Raster raster = CurrentRaster();
    if (!raster.error.empty()) {
      return raster.error;
    }
  }
  return {};
}

void Viewer::Handle(const ViewerInput& input) {
  if (input.toggle_play) {
    playing_ = !playing_;
    anim_ = 0.f;
  }
  if (input.palette_dir != 0 && palette_count() > 0) {
    palette_picked_ = true;
    palette_index_ = Wrap(palette_index_, input.palette_dir, palette_count());
  }
  const int stride = input.fast ? kFastSkip : 1;
  if (input.file_dir != 0 && file_count() > 0) {
    file_index_ = Wrap(file_index_, input.file_dir * stride, file_count());
    const std::string loaded = LoadCurrent();
    error_ = loaded;
    if (sprite_count() > 0 && sprite_index_ >= sprite_count()) {
      sprite_index_ = 0;
    }
    if (frame_count() == 0) {
      frame_index_ = 0;
    } else if (frame_index_ >= frame_count()) {
      frame_index_ = 0;
    }
    RefreshPalette();
  }
  if (input.sprite_dir != 0 && sprite_count() > 0) {
    sprite_index_ = Wrap(sprite_index_, input.sprite_dir * stride, sprite_count());
    if (frame_count() == 0) {
      frame_index_ = 0;
    } else if (frame_index_ >= frame_count()) {
      frame_index_ = 0;
    }
    RefreshPalette();
  }
  if (input.frame_dir != 0 && frame_count() > 0) {
    playing_ = false;
    anim_ = 0.f;
    frame_index_ = Wrap(frame_index_, input.frame_dir * stride, frame_count());
  } else if (playing_ && frame_count() > 0) {
    anim_ += input.dt;
    int steps = 0;
    while (anim_ >= kAnimStep && steps < 32) {
      anim_ -= kAnimStep;
      frame_index_ = Wrap(frame_index_, 1, frame_count());
      ++steps;
    }
  }
}

int Viewer::sprite_count() const {
  if (kind_ == Kind::Csp) {
    const auto& file = std::get<CspFile>(data_);
    if (file.records_per_group == 0 || file.frames.empty()) {
      return 0;
    }
    return static_cast<int>((file.frames.size() + file.records_per_group - 1) / file.records_per_group);
  }
  if (kind_ == Kind::Banks) {
    return static_cast<int>(std::get<BankContainer>(data_).banks.size()) * kBankSlots * kBankDirs * kBankLayers;
  }
  if (kind_ == Kind::Archive) {
    return static_cast<int>(std::get<ArchiveFile>(data_).entries.size());
  }
  return 0;
}

int Viewer::frame_count() const {
  if (kind_ == Kind::Csp) {
    const auto& file = std::get<CspFile>(data_);
    if (file.records_per_group == 0) {
      return 0;
    }
    const int start = sprite_index_ * static_cast<int>(file.records_per_group);
    const int remain = static_cast<int>(file.frames.size()) - start;
    if (remain <= 0) {
      return 0;
    }
    const int group = static_cast<int>(file.records_per_group);
    return remain < group ? remain : group;
  }
  if (kind_ == Kind::Banks) {
    return sprite_count() > 0 ? kBankFrames : 0;
  }
  if (kind_ == Kind::Archive) {
    return sprite_count() > 0 ? 1 : 0;
  }
  return 0;
}

std::string Viewer::file_name() const {
  if (file_index_ < 0 || file_index_ >= static_cast<int>(files_.size())) {
    return {};
  }
  return files_[static_cast<size_t>(file_index_)].name;
}

bool Viewer::HasGamePalette() const {
  for (const NamedPalette& named : palettes_) {
    if (named.from_entry4) {
      return true;
    }
  }
  return false;
}

const Palette* Viewer::palette() const {
  if ((kind_ == Kind::Csp || kind_ == Kind::Banks) && !palette_picked_) {
    for (const NamedPalette& named : palettes_) {
      if (named.from_entry4) {
        return &named.palette;
      }
    }
    return nullptr;
  }
  if (palettes_.empty()) {
    return nullptr;
  }
  const int index = std::clamp(palette_index_, 0, static_cast<int>(palettes_.size()) - 1);
  return &palettes_[static_cast<size_t>(index)].palette;
}

Result<Frame> Viewer::CurrentFrame() const {
  const Raster raster = CurrentRaster();
  if (!raster.error.empty()) {
    return Result<Frame>::Fail(raster.error);
  }
  Frame frame;
  frame.empty = raster.empty;
  frame.width = raster.width;
  frame.height = raster.height;
  frame.pixels = raster.pixels;
  return Result<Frame>::Success(std::move(frame));
}

std::string Viewer::LoadCurrent() {
  kind_ = Kind::None;
  data_ = std::monostate{};
  fixed_w_ = 0;
  fixed_h_ = 0;
  if (file_index_ < 0 || file_index_ >= static_cast<int>(files_.size())) {
    return "no sprite file selected";
  }
  const FileRef& file = files_[static_cast<size_t>(file_index_)];
  const FileBytes bytes = ReadFileBytes(file.path);
  if (!bytes.error.empty()) {
    return bytes.error;
  }
  const std::filesystem::path path(file.path);
  const uint8_t* data = bytes.bytes.data();
  const size_t size = bytes.bytes.size();
  const FrameSize fixed = FixedSpriteSize(file.name);
  if (AsciiExt(path, ".csp")) {
    // decoder answer 2026-12-07, spec PR pending: shipped .csp files use group size 8.
    if (fixed.width > 0) {
      if (size < 2) {
        return "csp is shorter than the group count";
      }
      const unsigned group = static_cast<unsigned>(data[0]) | (static_cast<unsigned>(data[1]) << 8);
      if (group != 8) {
        return "csp group size is " + std::to_string(group) + ", expected 8";
      }
    }
    auto parsed = ParseCsp(data, size, fixed.width, fixed.height);
    if (!parsed) {
      return parsed.error;
    }
    data_ = std::move(parsed.value);
    kind_ = Kind::Csp;
    return {};
  }
  if (AsciiExt(path, ".23")) {
    auto parsed = ParseBankContainer(data, size);
    if (!parsed) {
      return parsed.error;
    }
    fixed_w_ = fixed.width;
    fixed_h_ = fixed.height;
    data_ = std::move(parsed.value);
    kind_ = Kind::Banks;
    return {};
  }
  if (AsciiExt(path, ".dat")) {
    auto parsed = ParseArchive(data, size);
    if (!parsed) {
      return parsed.error;
    }
    data_ = std::move(parsed.value);
    kind_ = Kind::Archive;
    return {};
  }
  return "unsupported sprite file";
}

void Viewer::ConsiderPalette(const Palette& palette, int entry) {
  for (NamedPalette& existing : palettes_) {
    if (existing.palette == palette) {
      if (entry == 4) {
        existing.from_entry4 = true;
        existing.label = "ENTRY 4";
      }
      return;
    }
  }
  NamedPalette named;
  named.palette = palette;
  named.label = "ENTRY " + std::to_string(entry);
  named.from_entry4 = entry == 4;
  palettes_.push_back(std::move(named));
}

void Viewer::LoadPalettes() {
  palettes_.clear();
  notes_.clear();
  if (!root_.empty()) {
    const DataDirList found = FindFilesNamed(root_, "beatdown.dat");
    if (!found.error.empty()) {
      notes_.push_back(found.error);
    }
    for (const std::string& rel : found.files) {
      const ResolvedPath resolved = ResolveDataFile(root_, rel);
      if (!resolved.error.empty()) {
        notes_.push_back(resolved.error);
        continue;
      }
      const FileBytes bytes = ReadFileBytes(resolved.path);
      if (!bytes.error.empty()) {
        notes_.push_back(bytes.error);
        continue;
      }
      auto archive = ParseArchive(bytes.bytes.data(), bytes.bytes.size());
      if (!archive) {
        notes_.push_back(rel + ": " + archive.error);
        continue;
      }
      for (int i = 0; i < static_cast<int>(archive.value.entries.size()); ++i) {
        const ArchiveEntry& entry = archive.value.entries[static_cast<size_t>(i)];
        if (entry.kind == ArchiveEntry::Kind::Bmp && entry.error.empty() && !entry.image.palette.colors.empty()) {
          ConsiderPalette(entry.image.palette, i);
        }
      }
    }
  }
  default_palette_ = 0;
  for (int i = 0; i < static_cast<int>(palettes_.size()); ++i) {
    if (palettes_[static_cast<size_t>(i)].from_entry4) {
      default_palette_ = i;
    }
  }
  palette_index_ = default_palette_;
  palette_picked_ = false;
}

int Viewer::FindPalette(const Palette& palette) const {
  for (int i = 0; i < static_cast<int>(palettes_.size()); ++i) {
    if (palettes_[static_cast<size_t>(i)].palette == palette) {
      return i;
    }
  }
  return -1;
}

void Viewer::RefreshPalette() {
  if (palette_picked_) {
    return;
  }
  const Raster raster = CurrentRaster();
  if (raster.has_embedded) {
    const int match = FindPalette(raster.embedded);
    if (match >= 0) {
      palette_index_ = match;
    }
    return;
  }
  palette_index_ = default_palette_;
}

bool Viewer::MapFlat(int flat) {
  if (flat < 0 || flat >= FlatCount()) {
    return false;
  }
  if (kind_ == Kind::Csp) {
    const auto& file = std::get<CspFile>(data_);
    sprite_index_ = flat / static_cast<int>(file.records_per_group);
    frame_index_ = flat % static_cast<int>(file.records_per_group);
    return true;
  }
  if (kind_ == Kind::Banks) {
    const int bank = flat / kBankRecordCount;
    const int record = flat % kBankRecordCount;
    const int slot = record / 128;
    int rem = record % 128;
    const int dir = rem / 16;
    rem %= 16;
    const int frame = rem / 2;
    const int layer = rem % 2;
    sprite_index_ = ((bank * kBankSlots + slot) * kBankDirs + dir) * kBankLayers + layer;
    frame_index_ = frame;
    return true;
  }
  if (kind_ == Kind::Archive) {
    sprite_index_ = flat;
    frame_index_ = 0;
    return true;
  }
  return false;
}

int Viewer::FlatCount() const {
  if (kind_ == Kind::Csp) {
    return static_cast<int>(std::get<CspFile>(data_).frames.size());
  }
  if (kind_ == Kind::Banks) {
    return static_cast<int>(std::get<BankContainer>(data_).banks.size()) * kBankRecordCount;
  }
  if (kind_ == Kind::Archive) {
    return static_cast<int>(std::get<ArchiveFile>(data_).entries.size());
  }
  return 0;
}

int Viewer::FlatIndex() const {
  if (kind_ == Kind::Csp) {
    const auto& file = std::get<CspFile>(data_);
    return sprite_index_ * static_cast<int>(file.records_per_group) + frame_index_;
  }
  if (kind_ == Kind::Banks) {
    return BankFlat(sprite_index_, frame_index_);
  }
  if (kind_ == Kind::Archive) {
    return sprite_index_;
  }
  return 0;
}

Viewer::Raster Viewer::RasterAtFlat(int flat) const {
  Raster raster;
  if (flat < 0 || flat >= FlatCount()) {
    raster.error = "frame is out of range";
    return raster;
  }
  if (kind_ == Kind::Csp) {
    const Frame& frame = std::get<CspFile>(data_).frames[static_cast<size_t>(flat)];
    raster.empty = frame.empty;
    raster.width = frame.width;
    raster.height = frame.height;
    raster.pixels = frame.pixels;
    return raster;
  }
  if (kind_ == Kind::Banks) {
    const auto& banks = std::get<BankContainer>(data_);
    const int bank = flat / kBankRecordCount;
    const int record = flat % kBankRecordCount;
    auto decoded = DecodeBankRecord(banks.banks[static_cast<size_t>(bank)][static_cast<size_t>(record)], fixed_w_,
                                    fixed_h_);
    if (!decoded) {
      raster.error = decoded.error;
      return raster;
    }
    raster.empty = decoded.value.empty;
    raster.width = decoded.value.width;
    raster.height = decoded.value.height;
    raster.pixels = std::move(decoded.value.pixels);
    return raster;
  }
  const ArchiveEntry& entry = std::get<ArchiveFile>(data_).entries[static_cast<size_t>(flat)];
  if (entry.kind == ArchiveEntry::Kind::Wav) {
    raster.empty = true;
    raster.note = "WAV";
    return raster;
  }
  if (entry.kind == ArchiveEntry::Kind::Empty) {
    raster.empty = true;
    raster.note = "EMPTY";
    return raster;
  }
  if (entry.kind != ArchiveEntry::Kind::Bmp || !entry.error.empty()) {
    raster.error = entry.error.empty() ? "entry is not a BMP" : entry.error;
    return raster;
  }
  raster.width = entry.image.width;
  raster.height = entry.image.height;
  raster.pixels.reserve(entry.image.indices.size());
  for (uint8_t index : entry.image.indices) {
    raster.pixels.push_back(static_cast<int16_t>(index));
  }
  raster.has_embedded = true;
  raster.embedded = entry.image.palette;
  return raster;
}

Viewer::Raster Viewer::CurrentRaster() const {
  if (kind_ == Kind::None) {
    Raster raster;
    raster.error = error_.empty() ? "no sprite file" : error_;
    return raster;
  }
  if (FlatCount() <= 0) {
    Raster raster;
    raster.error = error_.empty() ? "file has no frames" : error_;
    return raster;
  }
  return RasterAtFlat(FlatIndex());
}

const Palette* Viewer::DrawPalette(const Raster& raster) const {
  // decoder answer 2026-12-07, spec PR pending: a DAT bmp shown alone uses its
  // embedded table. .csp and alforno.23 have no palette and use entry 4.
  if (!palette_picked_ && raster.has_embedded && !raster.embedded.colors.empty()) {
    return &raster.embedded;
  }
  if ((kind_ == Kind::Csp || kind_ == Kind::Banks) && !palette_picked_) {
    for (const NamedPalette& named : palettes_) {
      if (named.from_entry4) {
        return &named.palette;
      }
    }
    return nullptr;
  }
  if (!palettes_.empty()) {
    const int index = std::clamp(palette_index_, 0, static_cast<int>(palettes_.size()) - 1);
    return &palettes_[static_cast<size_t>(index)].palette;
  }
  return nullptr;
}

SpritePlacement Viewer::Placement(int fb_width, int fb_height) const {
  SpritePlacement place;
  const Raster raster = CurrentRaster();
  if (!raster.error.empty() || raster.empty || raster.width <= 0 || raster.height <= 0) {
    return place;
  }
  const int avail_w = fb_width - 2 * kMargin;
  const int avail_h = fb_height - kHeaderH - kStripH - kFooterH - 2 * kMargin;
  if (avail_w <= 0 || avail_h <= 0) {
    return place;
  }
  int scale = std::min(avail_w / raster.width, avail_h / raster.height);
  if (scale < 1) {
    scale = 1;
  }
  place.scale = scale;
  place.width = raster.width;
  place.height = raster.height;
  place.x = kMargin + (avail_w - raster.width * scale) / 2;
  place.y = kHeaderH + kStripH + kMargin + (avail_h - raster.height * scale) / 2;
  place.visible = true;
  return place;
}

void Viewer::Draw(Framebuffer& fb) const {
  fb.Clear(kBg);
  fb.FillRect(0, 0, fb.width(), kHeaderH, kBar);
  fb.FillRect(0, fb.height() - kFooterH, fb.width(), kFooterH, kBar);

  const int max_text = fb.width() - 8;
  const std::string shown = file_name().empty() ? std::string("NO FILE") : file_name();
  const std::string file_line =
      "FILE " + std::to_string(file_count() == 0 ? 0 : file_index_) + " OF " + std::to_string(file_count()) + " " +
      shown;
  DrawText(fb, 4, 2, Fit(file_line, max_text), kInk, 1);

  std::string sprite_line = "SPRITE " + std::to_string(sprite_index_) + " OF " + std::to_string(sprite_count());
  if (kind_ == Kind::Banks && sprite_count() > 0) {
    int bank = 0;
    int slot = 0;
    int dir = 0;
    int layer = 0;
    SplitBankSprite(sprite_index_, bank, slot, dir, layer);
    sprite_line += " B" + std::to_string(bank) + " S" + std::to_string(slot) + " D" + std::to_string(dir) + " L" +
                   std::to_string(layer);
  } else if (kind_ == Kind::Csp) {
    sprite_line += " GROUP " + std::to_string(sprite_index_);
  } else if (kind_ == Kind::Archive) {
    sprite_line += " ENTRY " + std::to_string(sprite_index_);
  }
  DrawText(fb, 4, 11, Fit(sprite_line, max_text), kInk, 1);

  const Raster raster = CurrentRaster();
  std::string size = "EMPTY";
  if (!raster.note.empty()) {
    size = raster.note;
  } else if (!raster.error.empty()) {
    size = "ERR";
  } else if (!raster.empty && raster.width > 0) {
    size = std::to_string(raster.width) + "X" + std::to_string(raster.height);
  }
  const std::string frame_line = "FRAME " + std::to_string(frame_index_) + " OF " + std::to_string(frame_count()) +
                                  " AT " + std::to_string(FlatIndex()) + " SIZE " + size;
  DrawText(fb, 4, 20, Fit(frame_line, max_text), kInk, 1);

  const int shown_pal = palette_count() == 0 ? 0 : std::clamp(palette_index_, 0, palette_count() - 1);
  std::string pal_label = "NO PALETTE";
  if (const Palette* active = DrawPalette(raster)) {
    if (!palettes_.empty() && (palette_picked_ || kind_ == Kind::Archive)) {
      pal_label = palettes_[static_cast<size_t>(shown_pal)].label;
    } else if (HasGamePalette()) {
      pal_label = "ENTRY 4";
    } else if (raster.has_embedded) {
      pal_label = "EMBEDDED";
    }
    (void)active;
  }
  std::string pal_line = "PAL " + std::to_string(shown_pal) + " OF " + std::to_string(palette_count()) + " " + pal_label;
  if (playing_) {
    pal_line += " PLAY";
  }
  DrawText(fb, 4, 29, Fit(pal_line, max_text), kInk, 1);

  const Palette* strip = DrawPalette(raster);
  if (strip != nullptr && !strip->colors.empty()) {
    const int count = static_cast<int>(strip->colors.size());
    int cell = fb.width() / count;
    if (cell < 1) {
      cell = 1;
    }
    const int used = cell * count;
    int x = used <= fb.width() ? (fb.width() - used) / 2 : 0;
    const int y = kHeaderH;
    for (int i = 0; i < count && x < fb.width(); ++i) {
      const int w = std::min(cell, fb.width() - x);
      fb.FillRect(x, y, w, kStripH, strip->colors[static_cast<size_t>(i)]);
      x += cell;
    }
  }

  const SpritePlacement place = Placement(fb.width(), fb.height());
  const int content_y = kHeaderH + kStripH + 24;
  if (!raster.error.empty()) {
    DrawText(fb, 8, content_y, Fit(raster.error, max_text), kBad, 1);
  } else if (!place.visible) {
    const std::string label = raster.note.empty() ? std::string("EMPTY") : raster.note;
    DrawText(fb, 8, content_y, label, kInk, 2);
  } else {
    const int tw = raster.width * place.scale;
    const int th = raster.height * place.scale;
    constexpr int check = 8;
    for (int y = 0; y < th; y += check) {
      for (int x = 0; x < tw; x += check) {
        const bool alt = (((x / check) ^ (y / check)) & 1) != 0;
        const int w = std::min(check, tw - x);
        const int h = std::min(check, th - y);
        fb.FillRect(place.x + x, place.y + y, w, h, alt ? kCheckB : kCheckA);
      }
    }
    const Palette* palette = DrawPalette(raster);
    if (palette == nullptr) {
      DrawText(fb, 8, content_y, "NO GAME PALETTE", kBad, 1);
    } else {
      for (int y = 0; y < raster.height; ++y) {
        for (int x = 0; x < raster.width; ++x) {
          const int16_t index = raster.pixels[static_cast<size_t>(y * raster.width + x)];
          if (index < 0) {
            continue;
          }
          fb.FillRect(place.x + x * place.scale, place.y + y * place.scale, place.scale, place.scale,
                      Lookup(*palette, index));
        }
      }
    }
  }

  const char* hint = playing_ ? "A PAUSE  X/Y PAL  B BACK  PADDLE SKIP" : "A PLAY  X/Y PAL  B BACK  PADDLE SKIP";
  DrawText(fb, 4, fb.height() - kFooterH + 1, hint, kInk, 1);
  DrawText(fb, 4, fb.height() - 8, "ARROWS  BRACKETS  ENTER  Q/E  BKSP  SHIFT", kInk, 1);
}

Result<RgbaImage> Viewer::RenderSheet(int max_frames) const {
  const int total = FlatCount();
  if (total <= 0) {
    return Result<RgbaImage>::Fail(error_.empty() ? "file has no frames" : error_);
  }
  const int count = max_frames <= 0 ? total : std::min(max_frames, total);
  int columns = 8;
  if (kind_ == Kind::Csp) {
    const int group = static_cast<int>(std::get<CspFile>(data_).records_per_group);
    if (group >= 1 && group <= 64) {
      columns = group;
    }
  }
  std::vector<Raster> cells;
  cells.reserve(static_cast<size_t>(count));
  int cell_w = 1;
  int cell_h = 1;
  for (int i = 0; i < count; ++i) {
    Raster cell = RasterAtFlat(i);
    if (!cell.error.empty()) {
      return Result<RgbaImage>::Fail("frame " + std::to_string(i) + ": " + cell.error);
    }
    if (cell.width > cell_w) {
      cell_w = cell.width;
    }
    if (cell.height > cell_h) {
      cell_h = cell.height;
    }
    cells.push_back(std::move(cell));
  }
  const int rows = (count + columns - 1) / columns;
  constexpr int gap = 1;
  const long long image_w = static_cast<long long>(columns) * cell_w + static_cast<long long>(columns - 1) * gap;
  const long long image_h = static_cast<long long>(rows) * cell_h + static_cast<long long>(rows - 1) * gap;
  if (image_w <= 0 || image_h <= 0 || image_w > 20000 || image_h > 20000 || image_w * image_h > kMaxSheetPixels) {
    return Result<RgbaImage>::Fail("sheet exceeds 16 megapixels; pass --frames");
  }

  RgbaImage image;
  image.width = static_cast<int>(image_w);
  image.height = static_cast<int>(image_h);
  image.pixels.assign(static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4, 0);
  for (int i = 0; i < image.width * image.height; ++i) {
    uint8_t* p = image.pixels.data() + static_cast<size_t>(i) * 4;
    p[0] = kSheetBg.r;
    p[1] = kSheetBg.g;
    p[2] = kSheetBg.b;
    p[3] = 255;
  }
  for (int i = 0; i < count; ++i) {
    const Raster& cell = cells[static_cast<size_t>(i)];
    if (cell.empty || cell.width <= 0 || cell.height <= 0) {
      continue;
    }
    const Palette* palette = DrawPalette(cell);
    if (palette == nullptr) {
      return Result<RgbaImage>::Fail("game palette is BEATDOWN.DAT entry 4");
    }
    const int col = i % columns;
    const int row = i / columns;
    const int origin_x = col * (cell_w + gap);
    const int origin_y = row * (cell_h + gap);
    for (int y = 0; y < cell.height; ++y) {
      for (int x = 0; x < cell.width; ++x) {
        const int16_t index = cell.pixels[static_cast<size_t>(y * cell.width + x)];
        const Color color = index < 0 ? kSheetClear : Lookup(*palette, index);
        PutPixel(image, origin_x + x, origin_y + y, color);
      }
    }
  }
  return Result<RgbaImage>::Success(std::move(image));
}

} // namespace bd
