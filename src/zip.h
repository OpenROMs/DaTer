#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "header.h"

namespace dater {

// Metadata read straight from the ZIP central directory. Nothing is
// extracted, so listing a multi-gigabyte archive costs only the directory.
struct ZipEntryMeta {
  std::string name;
  uint32_t crc = 0;
  uint64_t size = 0;
  bool is_dir = false;
  // Filled only when zip_hash_entries() is asked for them.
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

bool is_zip_file(const std::string& path);

bool zip_list_meta(const std::string& path, std::vector<ZipEntryMeta>& entries,
                   std::string& error);

// Computes MD5/SHA1 for every regular entry by streaming decompression
// through the hash objects (no full entry is buffered).
bool zip_hash_entries(const std::string& path,
                      std::vector<ZipEntryMeta>& entries, bool want_md5,
                      bool want_sha1, std::string& error,
                      bool want_alt = false);

}  // namespace dater
