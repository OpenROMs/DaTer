#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dater {

// Shared semantic model. Both the Logiqx XML parser and the legacy
// ClrMamePro text parser produce exactly this structure.
struct Rom {
  std::string name;
  uint64_t size = 0;
  bool has_size = false;
  std::string crc;   // normalised: lowercase, 8 hex digits
  std::string md5;   // lowercase, 32 hex digits
  std::string sha1;  // lowercase, 40 hex digits
  std::string merge; // merged-set alias from the DAT, when present
  bool nodump = false;

  bool has_checksum() const {
    return !crc.empty() || !md5.empty() || !sha1.empty();
  }
};

// A CHD disk entry from a MAME-style DAT. Disk names are stored without the
// .chd extension, exactly as the DAT expresses them.
struct Disk {
  std::string name;
  std::string sha1;  // lowercase, 40 hex digits
  std::string merge;
};

struct Game {
  std::string name;
  std::string description;
  std::string cloneof;
  std::vector<Rom> roms;
  std::vector<Disk> disks;
};

struct Dat {
  std::string path;
  std::string name;
  std::string description;
  std::string version;
  std::string author;
  std::string homepage;
  std::vector<Game> games;
};

enum class DatFormat { LogiqxXml, ClrMamePro, Unknown };

DatFormat detect_dat_format(const std::string& path, std::string& error);

bool parse_dat_file(const std::string& path, Dat& out, std::string& error);

bool parse_logiqx_file(const std::string& path, Dat& out, std::string& error);
bool parse_clrmamepro_file(const std::string& path, Dat& out,
                           std::string& error);

// In-memory variants used by the test suite.
bool parse_logiqx_string(const std::string& xml, Dat& out, std::string& error);
bool parse_clrmamepro_string(const std::string& text, Dat& out,
                             std::string& error);

std::string normalize_crc(const std::string& value);
std::string normalize_md5(const std::string& value);
std::string normalize_sha1(const std::string& value);

}  // namespace dater
