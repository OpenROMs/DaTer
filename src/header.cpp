#include "header.h"

#include <cstring>

namespace dater {
namespace {

bool has_bytes(const uint8_t* data, size_t size, size_t offset,
               const void* expected, size_t length) {
  if (offset > size || length > size - offset) return false;
  return std::memcmp(data + offset, expected, length) == 0;
}

}  // namespace

HeaderInfo detect_header(const uint8_t* data, size_t size) {
  if (data == nullptr || size == 0) return {};

  if (has_bytes(data, size, 0, "NES\x1A", 4)) return {HeaderType::NES, 16};
  if (has_bytes(data, size, 0, "FDS\x1A", 4)) return {HeaderType::FDS, 16};

  if (size >= 64 &&
      (has_bytes(data, size, 0, "LYNX", 4) ||
       has_bytes(data, size, 6, "BS9", 3))) {
    return {HeaderType::Lynx, 64};
  }

  if (size >= 512 &&
      (has_bytes(data, size, 22, "\xAA\xBB\x04", 3) ||
       has_bytes(data, size, 22, "SUPERUFO", 8))) {
    return {HeaderType::SNES, 512};
  }

  if (size >= 128 &&
      (has_bytes(data, size, 1, "ATARI7800", 9) ||
       has_bytes(data, size, 100, "ACTUAL CART DATA STARTS HERE",
                 sizeof("ACTUAL CART DATA STARTS HERE") - 1))) {
    return {HeaderType::A7800, 128};
  }

  if (size >= 512 && has_bytes(data, size, 0,
                               "\x40\x00\x00\x00\x00\x00\x00\x00\xAA\xBB\x02",
                               11)) {
    return {HeaderType::PCE, 512};
  }

  if (size >= 8 &&
      (has_bytes(data, size, 0, "PSID", 4) ||
       has_bytes(data, size, 0, "RSID", 4))) {
    const uint32_t declared =
        (static_cast<uint32_t>(data[6]) << 8) | data[7];
    const uint32_t length = (declared == 118 || declared == 124) ? declared : 118;
    return {HeaderType::PSID, length};
  }

  if (size >= 256 && has_bytes(data, size, 0, "SNES-SPC", 8)) {
    return {HeaderType::SPC, 256};
  }

  return {};
}

const char* header_type_name(HeaderType type) {
  switch (type) {
    case HeaderType::None: return "none";
    case HeaderType::NES: return "nes";
    case HeaderType::FDS: return "fds";
    case HeaderType::Lynx: return "lynx";
    case HeaderType::SNES: return "snes";
    case HeaderType::A7800: return "a7800";
    case HeaderType::PCE: return "pce";
    case HeaderType::PSID: return "psid";
    case HeaderType::SPC: return "spc";
  }
  return "none";
}

}  // namespace dater
