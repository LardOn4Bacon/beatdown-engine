#include "engine/datadir.hpp"

#include <algorithm>
#include <filesystem>

namespace bd {

DataDirList ListDataDir(const std::string& path) {
  DataDirList result;
  std::error_code ec;
  const std::filesystem::path root(path);
  if (!std::filesystem::is_directory(root, ec) || ec) {
    result.error = "data directory does not exist: " + path;
    return result;
  }
  const auto options = std::filesystem::directory_options::skip_permission_denied;
  std::filesystem::recursive_directory_iterator it(root, options, ec);
  if (ec) {
    result.error = "cannot list data directory: " + path;
    return result;
  }
  const std::filesystem::recursive_directory_iterator end;
  for (; it != end; it.increment(ec)) {
    if (ec) {
      ec.clear();
      continue;
    }
    std::error_code file_ec;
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

} // namespace bd
