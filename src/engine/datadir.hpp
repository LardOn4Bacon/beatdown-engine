#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bd {

struct DataDirList {
  std::vector<std::string> files;
  std::string error;
};

struct DataRoot {
  std::string path;
  std::string error;
};

struct ResolvedPath {
  std::string path;
  std::string error;
};

struct FileBytes {
  std::vector<uint8_t> bytes;
  std::string error;
};

// Names only. File bytes are not read and nothing is parsed.
DataDirList ListDataDir(const std::string& path);

// Game root, or the installer folder under Program_Executable_Files.
// A directory that already holds BEATDOWN.DAT or res/ is the payload.
DataRoot ResolveDataRoot(const std::string& path);

// Case-insensitive path relative to the payload root. Rejects ".." .
ResolvedPath ResolveDataFile(const std::string& root, const std::string& relative);

// Relative paths of .csp, .23, and .dat files, sorted without case.
DataDirList ListSpriteFiles(const std::string& root);

// Relative paths of .map files, sorted without case.
DataDirList ListMapFiles(const std::string& root);

// Recursive case-insensitive file-name match, relative paths, sorted.
DataDirList FindFilesNamed(const std::string& root, const std::string& filename);

// Case-insensitive file in one directory. Rejects directories. Follows a symlink.
ResolvedPath FindFileInDir(const std::string& directory, const std::string& filename);

// Case-insensitive directory directly under root. Follows a symlink.
ResolvedPath FindNamedDir(const std::string& root, const std::string& name);

FileBytes ReadFileBytes(const std::string& path);

} // namespace bd
