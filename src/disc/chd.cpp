#include "disc/chd.h"

#include <array>
#include <cstring>
#include <fstream>
#include <string>

#include "common.h"
#include "hash.h"

namespace dater {
namespace {

constexpr size_t kProbeSize = 124;
constexpr size_t kMinimumHeader = 16;
constexpr size_t kSha1Size = 20;

uint32_t read_be32(const uint8_t* data) {
  return (static_cast<uint32_t>(data[0]) << 24) |
         (static_cast<uint32_t>(data[1]) << 16) |
         (static_cast<uint32_t>(data[2]) << 8) |
         static_cast<uint32_t>(data[3]);
}

}  // namespace

const char* chd_read_result_name(ChdReadResult result) {
  switch (result) {
    case ChdReadResult::Ok: return "ok";
    case ChdReadResult::NotChd: return "not_chd";
    case ChdReadResult::Truncated: return "truncated";
    case ChdReadResult::UnsupportedVersion: return "unsupported_version";
    case ChdReadResult::IoError: return "io_error";
  }
  return "io_error";
}

ChdReadResult read_chd_header(const std::string& path, ChdHeader& header,
                              std::string& error) {
  header = ChdHeader{};
  error.clear();

  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "Cannot open CHD: " + path;
    return ChdReadResult::IoError;
  }

  std::array<uint8_t, kProbeSize> raw{};
  in.read(reinterpret_cast<char*>(raw.data()),
          static_cast<std::streamsize>(raw.size()));
  const size_t got = static_cast<size_t>(in.gcount());
  if (got < kMinimumHeader) {
    error = "CHD header is truncated (need at least 16 bytes)";
    return ChdReadResult::Truncated;
  }
  if (std::memcmp(raw.data(), "MComprHD", 8) != 0) {
    error = "not a CHD file (missing MComprHD magic)";
    return ChdReadResult::NotChd;
  }

  header.header_length = read_be32(raw.data() + 8);
  header.version = read_be32(raw.data() + 12);

  size_t sha_offset = 0;
  size_t required = 0;
  switch (header.version) {
    case 4:
      sha_offset = 48;
      required = 68;
      break;
    case 5:
      sha_offset = 84;
      required = 104;
      break;
    default:
      error = "chd version unsupported: " + std::to_string(header.version) +
              " (supported: v4, v5)";
      return ChdReadResult::UnsupportedVersion;
  }

  if (got < required) {
    error = "CHD v" + std::to_string(header.version) + " header is truncated";
    return ChdReadResult::Truncated;
  }

  header.sha1 = to_hex(raw.data() + sha_offset, kSha1Size);
  return ChdReadResult::Ok;
}

ChdReadResult chd_sha1(const std::string& path, std::string& sha1,
                       std::string& error) {
  ChdHeader header;
  const ChdReadResult result = read_chd_header(path, header, error);
  if (result == ChdReadResult::Ok) sha1 = header.sha1;
  return result;
}

}  // namespace dater
