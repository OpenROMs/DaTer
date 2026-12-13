#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "header.h"

namespace dater {

// Hand-rolled streaming hashes. No external crypto library is used, matching
// the self-contained philosophy of OpenROM's core/src/hash.cpp.
class Crc32 {
 public:
  void update(const uint8_t* data, size_t length);
  uint32_t final() const;
  void reset() { state_ = 0xFFFFFFFFu; }

 private:
  uint32_t state_ = 0xFFFFFFFFu;
};

class Md5 {
 public:
  void update(const uint8_t* data, size_t length);
  std::array<uint8_t, 16> final();

 private:
  void transform(const uint8_t block[64]);
  uint32_t a_ = 0x67452301u;
  uint32_t b_ = 0xEFCDAB89u;
  uint32_t c_ = 0x98BADCFEu;
  uint32_t d_ = 0x10325476u;
  uint64_t total_ = 0;
  uint8_t buffer_[64]{};
  size_t buffer_len_ = 0;
};

class Sha1 {
 public:
  void update(const uint8_t* data, size_t length);
  std::array<uint8_t, 20> final();

 private:
  void transform(const uint8_t block[64]);
  uint32_t h_[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u,
                    0xC3D2E1F0u};
  uint64_t total_ = 0;
  uint8_t buffer_[64]{};
  size_t buffer_len_ = 0;
};

std::string to_hex(const uint8_t* data, size_t length);
std::string crc32_hex(uint32_t crc);

struct FileHashes {
  uint32_t crc = 0;
  uint64_t size = 0;
  std::string md5;
  std::string sha1;

  HeaderType header_type = HeaderType::None;
  uint32_t header_len = 0;
  bool has_alt = false;
  uint64_t alt_size = 0;
  uint32_t alt_crc = 0;
  std::string alt_md5;
  std::string alt_sha1;
};

// Streams data through CRC32 (always) and optionally MD5/SHA1, and can also
// hash the payload after a detected console header.
class StreamHasher {
 public:
  StreamHasher(bool want_md5, bool want_sha1, bool want_alt);

  void update(const uint8_t* data, size_t length);
  void finish(FileHashes& out);

 private:
  void feed_alt(const uint8_t* data, size_t length);

  bool want_md5_ = false;
  bool want_sha1_ = false;
  bool want_alt_ = false;

  Crc32 crc_;
  Md5 md5_;
  Sha1 sha1_;
  uint64_t size_ = 0;

  Crc32 alt_crc_;
  Md5 alt_md5_;
  Sha1 alt_sha1_;
  uint64_t alt_size_ = 0;

  HeaderInfo header_;
  bool header_known_ = false;
  uint8_t probe_[512]{};
  size_t probe_len_ = 0;
};

// Streams the file in bounded chunks; never loads it into memory.
bool hash_file(const std::string& path, bool want_md5, bool want_sha1,
               FileHashes& out, std::string& error);
bool hash_file_ex(const std::string& path, bool want_md5, bool want_sha1,
                  bool want_alt, FileHashes& out, std::string& error);

void hash_bytes(const uint8_t* data, size_t length, bool want_md5,
                bool want_sha1, FileHashes& out);
void hash_bytes_ex(const uint8_t* data, size_t length, bool want_md5,
                   bool want_sha1, bool want_alt, FileHashes& out);

}  // namespace dater
