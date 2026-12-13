#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace dater {

// Content-based platform hints. These are intentionally a hint layer on top
// of format_class.h, not a replacement for the Cartridge/Disc split.
enum class PlatformHint { Saturn, SegaCd, PcEngineCd, NeogeoCd };

const char* platform_hint_name(PlatformHint hint);
const char* platform_hint_label(PlatformHint hint);

struct PlatformHintInfo {
  std::string path;  // relative to the scanned folder
  PlatformHint platform = PlatformHint::Saturn;
};

// Reads only the first 4096 bytes. Returns nullopt when no known signature
// matches or the file cannot be opened.
std::optional<PlatformHint> sniff_platform(const std::string& path);

// Same detection over an already-read prefix, useful for tests and callers
// that already have a header buffer.
std::optional<PlatformHint> sniff_platform_bytes(const uint8_t* data,
                                                 size_t length);

}  // namespace dater
