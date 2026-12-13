#pragma once

#include <string>

namespace dater {

// Shared by --rename and --organize so both produce the same set names.
inline std::string safe_filename(std::string name) {
  for (char& c : name) {
    if (c == '/' || c == '\\') c = '_';
  }
  if (name == "." || name == "..") name.insert(name.begin(), '_');
  return name;
}

}  // namespace dater
