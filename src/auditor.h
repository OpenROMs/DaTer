#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "dat_parser.h"

namespace dater {

enum class SetStatus { Correct, Misnamed, Bad, Missing };

const char* status_name(SetStatus status);
const char* status_label(SetStatus status);

struct AuditOptions {
  bool hash_md5 = false;
  bool hash_sha1 = false;
  bool recursive = true;
  unsigned threads = 0;  // 0 = hardware_concurrency()
};

struct RomMatch {
  Rom expected;
  bool found = false;
  std::string actual_name;
  std::string actual_crc;
  std::string actual_md5;
  std::string actual_sha1;
  uint64_t actual_size = 0;
};

struct GameResult {
  Game game;
  SetStatus status = SetStatus::Missing;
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
  size_t correct = 0;
  size_t misnamed = 0;
  size_t bad = 0;
  size_t missing = 0;

  size_t total() const { return games.size(); }
};

bool audit(const std::string& dat_path, const std::string& folder,
           const AuditOptions& options, AuditReport& report,
           std::string& error);

std::string render_text(const AuditReport& report);
std::string render_json(const AuditReport& report);

// Renames Misnamed sets to their DAT names. When `apply` is false only the
// planned operations are recorded. Every action is appended to `log`.
bool rename_misnamed(AuditReport& report, bool apply, std::vector<std::string>& log,
                     std::string& error);

}  // namespace dater
