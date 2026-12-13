#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "content_unit.h"
#include "model.h"
#include "zip_writer.h"

namespace dater {

struct AuditReport;

struct EntryRef {
  uint32_t unit = 0;
  uint32_t entry = 0;
};

struct RomRef {
  uint32_t game = 0;
  uint32_t rom = 0;
};

// A content tuple. Empty fields are unknown and match anything when a group
// is being formed; two known fields must agree.
struct ContentKey {
  uint64_t size = 0;
  bool has_size = false;
  std::string crc;
  std::string md5;
  std::string sha1;

  bool empty() const {
    return crc.empty() && md5.empty() && sha1.empty();
  }
};

struct ContentGroup {
  ContentKey key;
  std::vector<EntryRef> entries;
  std::vector<RomRef> roms;
  bool has_alt = false;
  ContentKey alt_key;
};

struct DedupStats {
  size_t groups = 0;                // groups with more than one entry
  size_t duplicate_entries = 0;     // entries beyond the first in each group
  uint64_t duplicate_bytes = 0;     // bytes represented by those duplicates
  uint64_t reclaimable_bytes = 0;   // duplicates the planner can remove
  uint64_t repack_required_bytes = 0;  // duplicates trapped inside ZIPs
  size_t unknown_groups = 0;        // groups with entries but no DAT owner
  size_t fixable_games = 0;
};

enum class FixOp { Copy, Hardlink, Move, Repack, LinkReplace, Delete };

const char* fix_op_name(FixOp op);

struct FixAction {
  FixOp op = FixOp::Copy;
  std::string source;
  std::string target;
  uint64_t bytes = 0;
  bool replace = false;
  size_t group_index = 0;
  std::string strategy;
  bool applied = false;
  bool verified = false;
  std::string error;
  ContentKey expected;
  std::vector<ZipSource> repack_sources;
};

struct FixResult {
  std::vector<FixAction> actions;
  size_t planned = 0;
  size_t applied = 0;
  size_t repacked = 0;
  size_t failed = 0;
  uint64_t planned_reclaimed_bytes = 0;
  uint64_t reclaimed_bytes = 0;
};

ContentKey key_from_entry(const Entry& entry);
ContentKey key_from_rom(const Rom& rom);
ContentKey alt_key_from_entry(const Entry& entry);
bool key_compatible(const ContentKey& a, const ContentKey& b);
void merge_key(ContentKey& target, const ContentKey& source);

std::vector<ContentGroup> build_groups(const std::vector<ContentUnit>& units,
                                       const Dat& dat);
void compute_dedup(AuditReport& report,
                   const std::vector<ContentGroup>& groups);

bool entry_path(const std::vector<ContentUnit>& units, const EntryRef& ref,
                std::string& path, bool& in_zip);

FixResult plan_fixes(AuditReport& report, bool prefer_hardlink,
                     bool allow_move, bool allow_repack = false);
bool apply_fixes(FixResult& result, bool apply, std::vector<std::string>& log,
                 std::string& error);

}  // namespace dater
