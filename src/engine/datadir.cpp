#include "engine/datadir.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <unordered_set>

namespace bd {
namespace {

char AsciiLower(char c) {
  if (c >= 'A' && c <= 'Z') {
    return static_cast<char>(c - 'A' + 'a');
  }
  return c;
}

bool AsciiEqual(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (AsciiLower(a[i]) != AsciiLower(b[i])) {
      return false;
    }
  }
  return true;
}

bool AsciiLess(std::string_view a, std::string_view b) {
  const size_t n = a.size() < b.size() ? a.size() : b.size();
  for (size_t i = 0; i < n; ++i) {
    const char ca = AsciiLower(a[i]);
    const char cb = AsciiLower(b[i]);
    if (ca < cb) {
      return true;
    }
    if (cb < ca) {
      return false;
    }
  }
  return a.size() < b.size();
}

std::filesystem::path FindChild(const std::filesystem::path& dir, std::string_view name, bool want_dir) {
  std::error_code ec;
  const auto options = std::filesystem::directory_options::skip_permission_denied;
  std::filesystem::directory_iterator it(dir, options, ec);
  if (ec) {
    return {};
  }
  const std::filesystem::directory_iterator end;
  for (; it != end; it.increment(ec)) {
    if (ec) {
      ec.clear();
      continue;
    }
    if (!AsciiEqual(it->path().filename().string(), name)) {
      continue;
    }
    std::error_code type_ec;
    const bool is_dir = it->is_directory(type_ec);
    if (type_ec || is_dir != want_dir) {
      continue;
    }
    return it->path();
  }
  return {};
}

bool SpriteExtension(const std::filesystem::path& path) {
  const std::string ext = path.extension().string();
  return AsciiEqual(ext, ".csp") || AsciiEqual(ext, ".23") || AsciiEqual(ext, ".dat");
}

bool MapExtension(const std::filesystem::path& path) {
  return AsciiEqual(path.extension().string(), ".map");
}

} // namespace

DataDirList ListDataDir(const std::string& path) {
  DataDirList result;
  std::error_code ec;
  const std::filesystem::path root(path);
  if (!std::filesystem::is_directory(root, ec) || ec) {
    result.error = "data directory does not exist: " + path;
    return result;
  }
  const auto options = std::filesystem::directory_options::skip_permission_denied |
                       std::filesystem::directory_options::follow_directory_symlink;
  std::filesystem::recursive_directory_iterator it(root, options, ec);
  if (ec) {
    result.error = "cannot list data directory: " + path;
    return result;
  }
  std::unordered_set<std::string> seen_dirs;
  const std::filesystem::recursive_directory_iterator end;
  for (; it != end; it.increment(ec)) {
    if (ec) {
      ec.clear();
      continue;
    }
    std::error_code file_ec;
    if (it->is_directory(file_ec) && !file_ec) {
      const std::filesystem::path canon = std::filesystem::weakly_canonical(it->path(), file_ec);
      if (!file_ec && !seen_dirs.insert(canon.string()).second) {
        it.disable_recursion_pending();
      }
      continue;
    }
    if (!it->is_regular_file(file_ec) || file_ec) {
      continue;
    }
    const std::filesystem::path rel = std::filesystem::relative(it->path(), root, file_ec);
    if (file_ec) {
      continue;
    }
    result.files.push_back(rel.generic_string());
  }
  std::sort(result.files.begin(), result.files.end());
  return result;
}

DataRoot ResolveDataRoot(const std::string& path) {
  DataRoot result;
  std::error_code ec;
  const std::filesystem::path given(path);
  if (!std::filesystem::is_directory(given, ec) || ec) {
    result.error = "data directory does not exist: " + path;
    return result;
  }
  if (!FindChild(given, "beatdown.dat", false).empty() || !FindChild(given, "res", true).empty()) {
    result.path = given.string();
    return result;
  }
  const std::filesystem::path nested = FindChild(given, "Program_Executable_Files", true);
  if (!nested.empty()) {
    result.path = nested.string();
    return result;
  }
  result.path = given.string();
  return result;
}

ResolvedPath ResolveDataFile(const std::string& root, const std::string& relative) {
  ResolvedPath result;
  if (relative.empty()) {
    result.error = "sprite path is empty";
    return result;
  }
  std::filesystem::path cursor(root);
  std::string part;
  auto push = [&](const std::string& name) -> bool {
    if (name.empty() || name == ".") {
      return true;
    }
    if (name == "..") {
      result.error = "sprite path leaves the data directory";
      return false;
    }
    const std::filesystem::path child = FindChild(cursor, name, false);
    const std::filesystem::path child_dir = FindChild(cursor, name, true);
    if (!child.empty() && child_dir.empty()) {
      cursor = child;
      return true;
    }
    if (!child_dir.empty() && child.empty()) {
      cursor = child_dir;
      return true;
    }
    if (!child.empty() && !child_dir.empty()) {
      cursor = child_dir;
      return true;
    }
    result.error = "sprite file not found: " + relative;
    return false;
  };
  for (char ch : relative) {
    if (ch == '/' || ch == '\\') {
      if (!push(part)) {
        return result;
      }
      part.clear();
    } else {
      part.push_back(ch);
    }
  }
  if (!push(part)) {
    return result;
  }
  std::error_code ec;
  if (!std::filesystem::is_regular_file(cursor, ec) || ec) {
    result.error = "sprite file not found: " + relative;
    return result;
  }
  result.path = cursor.string();
  return result;
}

DataDirList ListSpriteFiles(const std::string& root) {
  DataDirList listed = ListDataDir(root);
  if (!listed.error.empty()) {
    return listed;
  }
  DataDirList sprites;
  for (const std::string& rel : listed.files) {
    if (SpriteExtension(std::filesystem::path(rel))) {
      sprites.files.push_back(rel);
    }
  }
  std::sort(sprites.files.begin(), sprites.files.end(),
            [](const std::string& a, const std::string& b) { return AsciiLess(a, b); });
  return sprites;
}

DataDirList ListMapFiles(const std::string& root) {
  DataDirList listed = ListDataDir(root);
  if (!listed.error.empty()) {
    return listed;
  }
  DataDirList maps;
  for (const std::string& rel : listed.files) {
    if (MapExtension(std::filesystem::path(rel))) {
      maps.files.push_back(rel);
    }
  }
  std::sort(maps.files.begin(), maps.files.end(),
            [](const std::string& a, const std::string& b) { return AsciiLess(a, b); });
  return maps;
}

ResolvedPath FindNamedDir(const std::string& root, const std::string& name) {
  ResolvedPath result;
  if (root.empty() || name.empty()) {
    result.error = "directory not found: " + name;
    return result;
  }
  const std::filesystem::path child = FindChild(root, name, true);
  if (child.empty()) {
    result.error = "directory not found: " + name;
    return result;
  }
  result.path = child.string();
  return result;
}

ResolvedPath FindFileInDir(const std::string& directory, const std::string& filename) {
  ResolvedPath result;
  if (directory.empty() || filename.empty()) {
    result.error = "file not found: " + filename;
    return result;
  }
  const std::filesystem::path child = FindChild(directory, filename, false);
  if (child.empty()) {
    result.error = "file not found: " + filename;
    return result;
  }
  result.path = child.string();
  return result;
}

DataDirList FindFilesNamed(const std::string& root, const std::string& filename) {
  DataDirList listed = ListDataDir(root);
  if (!listed.error.empty()) {
    return listed;
  }
  DataDirList found;
  for (const std::string& rel : listed.files) {
    const std::filesystem::path path(rel);
    if (AsciiEqual(path.filename().string(), filename)) {
      found.files.push_back(rel);
    }
  }
  std::sort(found.files.begin(), found.files.end(),
            [](const std::string& a, const std::string& b) { return AsciiLess(a, b); });
  return found;
}

FileBytes ReadFileBytes(const std::string& path) {
  FileBytes result;
  constexpr uint64_t kMaxFileBytes = 256ull * 1024ull * 1024ull;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec) || ec) {
    result.error = "file not found: " + path;
    return result;
  }
  const auto file_size = std::filesystem::file_size(path, ec);
  if (ec) {
    result.error = "file could not be read: " + path;
    return result;
  }
  if (file_size > kMaxFileBytes) {
    result.error = "file exceeds 256MB: " + path;
    return result;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    result.error = "file could not be read: " + path;
    return result;
  }
  result.bytes.resize(static_cast<size_t>(file_size));
  if (file_size > 0) {
    in.read(reinterpret_cast<char*>(result.bytes.data()), static_cast<std::streamsize>(file_size));
    if (!in) {
      result.error = "file could not be read: " + path;
      result.bytes.clear();
    }
  }
  return result;
}

} // namespace bd
