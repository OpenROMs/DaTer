#pragma once

#include <cstddef>
#include <cstdint>

namespace dater {

// Fixed-size headers used by several console formats. The DAT usually hashes
// the payload, while the file on disk may include the header.
enum class HeaderType {
  None,
  NES,
  FDS,
  Lynx,
  SNES,
  A7800,
  PCE,
  PSID,
  SPC
};

struct HeaderInfo {
  HeaderType type = HeaderType::None;
  uint32_t length = 0;

  bool present() const { return type != HeaderType::None && length > 0; }
};

HeaderInfo detect_header(const uint8_t* data, size_t size);
const char* header_type_name(HeaderType type);

}  // namespace dater
