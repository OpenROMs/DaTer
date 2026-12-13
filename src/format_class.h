#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "common.h"

namespace dater {

enum class ContentFormat { Cartridge, Disc };

// Disc containers recognized by extension. Detection is deliberately
// extension-first; optional header signatures cover common containers.
inline bool is_disc_extension(const std::string& path) {
  static const char* const kDiscExtensions[] = {
      ".nkit.iso", ".nkit.gcz", ".nkit", ".iso",
      ".rvz",      ".wbfs",     ".cso",  ".gcz", ".chd",
  };
  for (const char* extension : kDiscExtensions) {
    if (ends_with_icase(path, extension)) return true;
  }
  return false;
}

inline ContentFormat classify_format(const std::string& path) {
  return is_disc_extension(path) ? ContentFormat::Disc
                                 : ContentFormat::Cartridge;
}

// Optional signature sniff for callers that already have a file header. The
// CLI uses the extension overload so scanning stays IO-free until a disc
// reader exists.
inline ContentFormat classify_format(const uint8_t* header, size_t length) {
  if (header == nullptr) return ContentFormat::Cartridge;
  if (length >= 8 && std::memcmp(header, "MComprHD", 8) == 0) {
    return ContentFormat::Disc;
  }
  if (length >= 3 && std::memcmp(header, "RVZ", 3) == 0) {
    return ContentFormat::Disc;
  }
  if (length >= 4 &&
      (std::memcmp(header, "WBFS", 4) == 0 ||
       std::memcmp(header, "CISO", 4) == 0)) {
    return ContentFormat::Disc;
  }
  // ISO9660 primary volume descriptor starts at sector 16, byte 1.
  if (length >= 0x8006 && std::memcmp(header + 0x8001, "CD001", 5) == 0) {
    return ContentFormat::Disc;
  }
  return ContentFormat::Cartridge;
}

inline ContentFormat classify_format(const std::string& path,
                                     const uint8_t* header, size_t length) {
  if (is_disc_extension(path)) return ContentFormat::Disc;
  return classify_format(header, length);
}

inline const char* format_name(ContentFormat format) {
  switch (format) {
    case ContentFormat::Cartridge: return "cartridge";
    case ContentFormat::Disc: return "disc";
  }
  return "cartridge";
}

}  // namespace dater
