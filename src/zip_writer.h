#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dater {

// One file to place into a canonical ZIP. `path` is either a loose file or a
// source ZIP; when `source_entry` is non-empty the entry is read from that ZIP.
struct ZipSource {
  std::string name;          // archive name, always using '/'
  std::string path;          // loose file or source ZIP path
  std::string source_entry;  // non-empty when path is a ZIP
  uint64_t expected_size = 0;
  uint32_t expected_crc = 0;
  bool has_expected = false;
  std::string expected_sha1;  // optional stronger check
};

// Writes a deterministic TorrentZip-style archive. The layout is canonical:
// '/' names, case-insensitive order with a case-sensitive tie-break, fixed
// 1996-12-24 23:32:00 timestamp, no extra fields or data descriptors, deflate
// level 9, a canonical 03 00 empty deflate stream, and a TORRENTZIPPED-<crc>
// comment over the central directory.
//
// This is LAYOUT-ONLY. Byte identity with a reference TorrentZip archive also
// depends on miniz's deflate matching zlib 1.1.3/1.2.x at level 9; that is not
// claimed here. Use zip_is_byte_identical_to_reference() to check a specific
// pair experimentally.
bool zip_write_canonical(const std::string& target,
                         const std::vector<ZipSource>& sources,
                         std::string& error);

// Re-reads a written ZIP and verifies every source entry by name, size, CRC32
// and, when provided, SHA1. Used by the repack planner before it replaces a
// source archive.
bool zip_verify_sources(const std::string& zip_path,
                        const std::vector<ZipSource>& sources,
                        std::string& error);

// EXPERIMENTAL: compares two archive files byte for byte. A true result means
// this pair is identical; it does not claim that DaTer's deflate stream matches
// zlib/TorrentZip in general.
bool zip_is_byte_identical_to_reference(const std::string& left,
                                        const std::string& right,
                                        std::string& error);

}  // namespace dater
