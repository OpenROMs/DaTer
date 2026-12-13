#include "disc/platform_sniff.h"

#include <array>
#include <cstring>
#include <fstream>
#include <string_view>

#include "common.h"

namespace dater {
namespace {

constexpr size_t kProbeSize = 4096;
constexpr size_t kPceWindow = 2048;
constexpr size_t kNeoGeoWindow = 0x800;

bool equals_at(const uint8_t* data, size_t length, size_t offset,
               std::string_view needle) {
  if (offset + needle.size() > length) return false;
  return std::memcmp(data + offset, needle.data(), needle.size()) == 0;
}

bool contains_in(const uint8_t* data, size_t length, std::string_view needle,
                 size_t start, size_t end) {
  if (needle.empty() || start >= length) return false;
  const size_t limit = end < length ? end : length;
  if (start >= limit || limit - start < needle.size()) return false;
  for (size_t i = start; i + needle.size() <= limit; ++i) {
    if (std::memcmp(data + i, needle.data(), needle.size()) == 0) return true;
  }
  return false;
}

}  // namespace

const char* platform_hint_name(PlatformHint hint) {
  switch (hint) {
    case PlatformHint::Saturn: return "saturn";
    case PlatformHint::SegaCd: return "sega_cd";
    case PlatformHint::PcEngineCd: return "pc_engine_cd";
    case PlatformHint::NeogeoCd: return "neo_geo_cd";
  }
  return "unknown";
}

const char* platform_hint_label(PlatformHint hint) {
  switch (hint) {
    case PlatformHint::Saturn: return "Sega Saturn";
    case PlatformHint::SegaCd: return "Sega CD / Mega-CD";
    case PlatformHint::PcEngineCd: return "PC-Engine CD / TurboGrafx-CD";
    case PlatformHint::NeogeoCd: return "Neo Geo CD";
  }
  return "Unknown";
}

std::optional<PlatformHint> sniff_platform_bytes(const uint8_t* data,
                                                 size_t length) {
  if (data == nullptr || length == 0) return std::nullopt;

  if (equals_at(data, length, 0x10, "SEGA SEGASATURN") ||
      equals_at(data, length, 0x00, "SEGA SATURN ")) {
    return PlatformHint::Saturn;
  }
  if (equals_at(data, length, 0x10, "SEGADISCSYSTEM") ||
      equals_at(data, length, 0x00, "SEGA_CD")) {
    return PlatformHint::SegaCd;
  }
  if (contains_in(data, length, "PC Engine CD-ROM SYSTEM", 0, kPceWindow)) {
    return PlatformHint::PcEngineCd;
  }
  if (contains_in(data, length, "NEO-GEO CD", 0, kNeoGeoWindow)) {
    return PlatformHint::NeogeoCd;
  }
  return std::nullopt;
}

std::optional<PlatformHint> sniff_platform(const std::string& path) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) return std::nullopt;
  std::array<uint8_t, kProbeSize> buffer{};
  in.read(reinterpret_cast<char*>(buffer.data()),
          static_cast<std::streamsize>(buffer.size()));
  const size_t got = static_cast<size_t>(in.gcount());
  return sniff_platform_bytes(buffer.data(), got);
}

}  // namespace dater
