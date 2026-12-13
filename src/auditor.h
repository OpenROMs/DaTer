#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "content_unit.h"
#include "dat_parser.h"
#include "dedup.h"
#include "disc/chd.h"
#include "disc/gamecube.h"
#include "disc/platform_sniff.h"
#include "model.h"
#include "organizer.h"

namespace dater {

enum class SetStatus { Correct, Misnamed, Bad, Missing };

const char* status_name(SetStatus status);
const char* status_label(SetStatus status);

// CHD files are report-only in this phase. The status distinguishes a header
// that cannot be read from a valid header that does not match the DAT.
enum class ChdStatus {
  Matched,
  Misnamed,
  Mismatched,
  Unmatched,
  UnsupportedVersion,
  NotChd,
  Truncated,
  IoError,
};

const char* chd_status_name(ChdStatus status);

struct ChdFileInfo {
  std::string path;
  std::string relative;
  bool read_only = true;
  ChdStatus status = ChdStatus::Unmatched;
  uint32_t version = 0;
  uint32_t header_length = 0;
  std::string sha1;
  std::string expected_sha1;
  std::string matched_game;
  std::string matched_name;
  std::string suggested_name;
  std::string error;
};

struct AuditOptions {
  bool hash_md5 = false;
  bool hash_sha1 = false;
  bool recursive = true;
  bool dedup = false;     // compute alternate-header hashes and dedup detail
  bool hardlink = false;  // prefer hardlinks when applying fixes
  bool move = false;      // allow moving a source instead of copying
  bool repack = false;    // allow rebuilding bad/missing sets as ZIPs
  unsigned threads = 0;   // 0 = hardware_concurrency()
};

struct RomMatch {
  Rom expected;
  bool found = false;
  bool via_alt = false;
  std::string actual_name;
  std::string actual_crc;
  std::string actual_md5;
  std::string actual_sha1;
  uint64_t actual_size = 0;
};

struct GameResult {
  Game game;
  SetStatus status = SetStatus::Missing;
  bool fixable = false;
  std::string matched_path;    // path to the file or directory that matched
  std::string matched_name;    // set name found on disk
  std::string suggested_name;  // rename target (basename)
  std::string detail;
  std::vector<RomMatch> roms;
};

struct AuditReport {
  Dat dat;
  std::string folder;
  AuditOptions options;
  unsigned threads_used = 1;
  std::vector<GameResult> games;
  std::vector<std::string> unknown_paths;
  std::vector<std::string> disc_paths;  // all detected disc images
  std::vector<GameCubeInfo> gamecube;   // read-only GameCube metadata/report
  std::vector<ChdFileInfo> chd;         // read-only CHD header report
  std::vector<PlatformHintInfo> platform_hints;  // additive content hints
  size_t correct = 0;
  size_t misnamed = 0;
  size_t bad = 0;
  size_t missing = 0;

  std::vector<ContentUnit> units;
  std::vector<ContentGroup> groups;
  // groups[rom_groups[game][rom]], or -1 when the ROM has no content group.
  std::vector<std::vector<int>> rom_groups;
  DedupStats dedup;
  FixResult fix_result;
  OrganizePlan organize;

  size_t total() const { return games.size(); }
};

bool audit(const std::string& dat_path, const std::string& folder,
           const AuditOptions& options, AuditReport& report,
           std::string& error);

// Lower-level pieces used by the multi-DAT router. scan_units() collects and
// hashes the folder once; audit_scanned() reuses that scan for each DAT.
bool scan_units(const std::string& folder, const AuditOptions& options,
                std::vector<ContentUnit>& units,
                std::vector<std::string>& disc_paths, unsigned& threads_used,
                std::string& error);
bool audit_scanned(const Dat& dat, const std::string& folder,
                   const AuditOptions& options,
                   const std::vector<ContentUnit>& units,
                   const std::vector<std::string>& disc_paths,
                   unsigned threads_used, AuditReport& report,
                   std::string& error);

std::string render_text(const AuditReport& report);
std::string render_json(const AuditReport& report);

// Renames Misnamed sets to their DAT names. When `apply` is false only the
// planned operations are recorded. Every action is appended to `log`.
// `only_paths`, when non-null, restricts renames to routed units.
bool rename_misnamed(AuditReport& report, bool apply, std::vector<std::string>& log,
                     std::string& error,
                     const std::vector<std::string>* only_paths = nullptr);

}  // namespace dater
