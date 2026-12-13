#pragma once

#include <cstdint>
#include <string>

namespace dater {

// MAME CHD headers are self-describing. v4 and v5 are the versions commonly
// found in DAT collections; v1-v3 and future versions are not interpreted.
enum class ChdReadResult {
  Ok,
  NotChd,
  Truncated,
  UnsupportedVersion,
  IoError,
};

struct ChdHeader {
  uint32_t version = 0;
  uint32_t header_length = 0;
  std::string sha1;  // combined SHA1 stored in the header
};

const char* chd_read_result_name(ChdReadResult result);

// Reads metadata only. No hunk data is read and no decompression is done.
ChdReadResult read_chd_header(const std::string& path, ChdHeader& header,
                              std::string& error);

// Convenience wrapper around read_chd_header().
ChdReadResult chd_sha1(const std::string& path, std::string& sha1,
                       std::string& error);

}  // namespace dater
