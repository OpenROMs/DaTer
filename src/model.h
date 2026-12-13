#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dat_parser.h"
#include "header.h"

namespace dater {

// One physical file: a loose file, a file inside a directory group, or an
// entry inside a ZIP archive.
struct Entry {
  std::string name;
  uint64_t size = 0;
  uint32_t crc = 0;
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

// A scanned layout unit. ZIPs and top-level files are one set each;
// subdirectories are grouped into one directory set each.
struct Unit {
  std::string path;
  std::string relative;
  bool is_zip = false;
  bool is_dir_group = false;
  bool is_disc = false;  // read-only disc image, not a cartridge fix source
  std::string set_name;
  std::vector<Entry> entries;
  std::string error;
};

}  // namespace dater
