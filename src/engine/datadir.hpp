#pragma once

#include <string>
#include <vector>

namespace bd {

struct DataDirList {
  std::vector<std::string> files;
  std::string error;
};

// Names only. File bytes are not read and nothing is parsed.
DataDirList ListDataDir(const std::string& path);

} // namespace bd
