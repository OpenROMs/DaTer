#include "dedup.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "auditor.h"
#include "common.h"
#include "hash.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace dater {
namespace {

namespace fs = std::filesystem;

std::string base_name(const std::string& value) {
  const size_t slash = value.find_last_of("/\\");
  return slash == std::string::npos ? value : value.substr(slash + 1);
}

std::string safe_name(std::string name) {
  for (char& c : name) {
    if (c == '/' || c == '\\') c = '_';
  }
  if (name.empty()) name = "set";
  if (name == "." || name == "..") name.insert(name.begin(), '_');
  return name;
}

const ContentUnit* find_unit(const AuditReport& report, const std::string& path) {
  for (const ContentUnit& unit : report.units) {
    if (unit.path() == path) return &unit;
  }
  return nullptr;
}

std::string target_for(const AuditReport& report, const Game& game,
                       size_t rom_index) {
  const fs::path root = from_utf8(report.folder);
  if (game.roms.size() == 1) {
    std::string name = base_name(game.roms[rom_index].name);
    if (name.empty()) name = game.name;
    return to_utf8(root / from_utf8(safe_name(name)));
  }
  const std::string dir = safe_name(game.name);
  std::string name = base_name(game.roms[rom_index].name);
  if (name.empty()) name = "rom" + std::to_string(rom_index);
  return to_utf8(root / from_utf8(dir) / from_utf8(safe_name(name)));
}

bool file_exists(const std::string& path) {
  std::error_code ec;
  return fs::is_regular_file(from_utf8(path), ec);
}

bool verify_key(const std::string& path, const ContentKey& key,
                std::string& error) {
  FileHashes hashes;
  if (!hash_file_ex(path, !key.md5.empty(), !key.sha1.empty(), false, hashes,
                    error)) {
    return false;
  }
  if (key.has_size && hashes.size != key.size) {
    error = "size mismatch";
    return false;
  }
  if (!key.crc.empty() && crc32_hex(hashes.crc) != key.crc) {
    error = "crc mismatch";
    return false;
  }
  if (!key.md5.empty() && hashes.md5 != key.md5) {
    error = "md5 mismatch";
    return false;
  }
  if (!key.sha1.empty() && hashes.sha1 != key.sha1) {
    error = "sha1 mismatch";
    return false;
  }
  return true;
}

bool same_filesystem(const fs::path& a, const fs::path& b) {
#ifdef _WIN32
  std::error_code ec;
  const fs::path root_a = fs::absolute(a, ec).root_name();
  const fs::path root_b = fs::absolute(b, ec).root_name();
  return !root_a.empty() && root_a == root_b;
#else
  struct stat stat_a {};
  struct stat stat_b {};
  if (stat(a.c_str(), &stat_a) != 0) return false;
  if (stat(b.c_str(), &stat_b) != 0) return false;
  return stat_a.st_dev == stat_b.st_dev;
#endif
}

bool ensure_parent(const fs::path& target, std::string& error) {
  std::error_code ec;
  const fs::path parent = target.parent_path();
  if (parent.empty()) return true;
  fs::create_directories(parent, ec);
  if (ec) {
    error = "cannot create " + to_utf8(parent) + ": " + ec.message();
    return false;
  }
  return true;
}

bool copy_file_to(const fs::path& source, const fs::path& target,
                  std::string& error) {
  std::error_code ec;
  fs::copy_file(source, target, fs::copy_options::none, ec);
  if (ec) {
    error = ec.message();
    return false;
  }
  return true;
}

bool hardlink_to(const fs::path& source, const fs::path& target,
                 std::string& error) {
  std::error_code ec;
  fs::create_hard_link(source, target, ec);
  if (ec) {
    error = ec.message();
    return false;
  }
  return true;
}

bool remove_file(const fs::path& path, std::string& error) {
  std::error_code ec;
  fs::remove(path, ec);
  if (ec) {
    error = ec.message();
    return false;
  }
  return true;
}

std::string temp_path_for(const fs::path& target) {
  static std::atomic<unsigned> counter{0};
  return to_utf8(target) + ".dater-tmp-" +
         std::to_string(counter.fetch_add(1) + 1);
}

bool create_link_or_copy(const fs::path& source, const fs::path& target,
                         bool prefer_hardlink, std::string& strategy,
                         std::string& error) {
  if (prefer_hardlink && same_filesystem(source, target.parent_path())) {
    if (hardlink_to(source, target, error)) {
      strategy = "hardlink";
      return true;
    }
    // Fall through to copy, but keep the reason in the strategy string.
    strategy = "copy (hardlink unavailable)";
  } else {
    strategy = prefer_hardlink ? "copy (different filesystem)" : "copy";
  }
  if (!copy_file_to(source, target, error)) return false;
  return true;
}

bool replace_with_verified(const fs::path& source, const fs::path& target,
                           const ContentKey& expected, bool prefer_hardlink,
                           std::string& strategy, uint64_t& reclaimed,
                           std::string& error) {
  if (!file_exists(to_utf8(target))) {
    error = "target is not a regular file";
    return false;
  }
  const std::string temp = temp_path_for(target);
  const fs::path temp_path = from_utf8(temp);
  std::string stale_error;
  remove_file(temp_path, stale_error);
  std::string create_error;
  if (!create_link_or_copy(source, temp_path, prefer_hardlink, strategy,
                           create_error)) {
    error = "cannot stage replacement: " + create_error;
    return false;
  }
  std::string verify_error;
  if (!verify_key(temp, expected, verify_error)) {
    std::string ignored;
    remove_file(temp_path, ignored);
    error = "verification failed for staged replacement: " + verify_error;
    return false;
  }
  std::string remove_error;
  if (!remove_file(target, remove_error)) {
    std::string ignored;
    remove_file(temp_path, ignored);
    error = "cannot remove old target: " + remove_error;
    return false;
  }
  std::error_code ec;
  fs::rename(temp_path, target, ec);
  if (ec) {
    std::string copy_error;
    if (!copy_file_to(temp_path, target, copy_error)) {
      error = "cannot install replacement: " + ec.message() +
              " (staged copy kept at " + temp + ")";
      return false;
    }
    std::string ignored;
    remove_file(temp_path, ignored);
  }
  if (strategy.rfind("hardlink", 0) == 0) reclaimed += expected.size;
  return true;
}

}  // namespace

const char* fix_op_name(FixOp op) {
  switch (op) {
    case FixOp::Copy: return "copy";
    case FixOp::Hardlink: return "hardlink";
    case FixOp::Move: return "move";
    case FixOp::Repack: return "repack";
    case FixOp::LinkReplace: return "link-replace";
    case FixOp::Delete: return "delete";
  }
  return "copy";
}

ContentKey key_from_entry(const Entry& entry) {
  ContentKey key;
  key.size = entry.size;
  key.has_size = true;
  key.crc = crc32_hex(entry.crc);
  key.md5 = entry.md5;
  key.sha1 = entry.sha1;
  return key;
}

ContentKey key_from_rom(const Rom& rom) {
  ContentKey key;
  key.size = rom.size;
  key.has_size = rom.has_size;
  key.crc = rom.crc;
  key.md5 = rom.md5;
  key.sha1 = rom.sha1;
  return key;
}

ContentKey alt_key_from_entry(const Entry& entry) {
  ContentKey key;
  key.size = entry.alt_size;
  key.has_size = true;
  key.crc = crc32_hex(entry.alt_crc);
  key.md5 = entry.alt_md5;
  key.sha1 = entry.alt_sha1;
  return key;
}

bool key_compatible(const ContentKey& a, const ContentKey& b) {
  if (a.has_size && b.has_size && a.size != b.size) return false;
  if (!a.crc.empty() && !b.crc.empty() && a.crc != b.crc) return false;
  if (!a.md5.empty() && !b.md5.empty() && a.md5 != b.md5) return false;
  if (!a.sha1.empty() && !b.sha1.empty() && a.sha1 != b.sha1) return false;
  return true;
}

void merge_key(ContentKey& target, const ContentKey& source) {
  if (!target.has_size && source.has_size) {
    target.size = source.size;
    target.has_size = true;
  }
  if (target.crc.empty()) target.crc = source.crc;
  if (target.md5.empty()) target.md5 = source.md5;
  if (target.sha1.empty()) target.sha1 = source.sha1;
}

namespace {

struct GroupIndex {
  std::unordered_map<std::string, std::vector<size_t>> crc;
  std::unordered_map<std::string, std::vector<size_t>> md5;
  std::unordered_map<std::string, std::vector<size_t>> sha1;
  std::unordered_map<std::string, std::vector<size_t>> alt_crc;
  std::unordered_map<std::string, std::vector<size_t>> alt_md5;
  std::unordered_map<std::string, std::vector<size_t>> alt_sha1;

  static void push(std::unordered_map<std::string, std::vector<size_t>>& table,
                   const std::string& key, size_t group) {
    if (key.empty()) return;
    auto& values = table[key];
    if (std::find(values.begin(), values.end(), group) == values.end()) {
      values.push_back(group);
    }
  }

  void add(size_t group, const ContentKey& key, bool alt) {
    auto& crc_table = alt ? alt_crc : crc;
    auto& md5_table = alt ? alt_md5 : md5;
    auto& sha1_table = alt ? alt_sha1 : sha1;
    push(crc_table, key.crc, group);
    push(md5_table, key.md5, group);
    push(sha1_table, key.sha1, group);
  }

  std::vector<size_t> candidates(const ContentKey& key, bool alt) const {
    std::vector<size_t> out;
    const auto& crc_table = alt ? alt_crc : crc;
    const auto& md5_table = alt ? alt_md5 : md5;
    const auto& sha1_table = alt ? alt_sha1 : sha1;
    auto gather = [&out](const std::unordered_map<std::string, std::vector<size_t>>& table,
                         const std::string& value) {
      if (value.empty()) return;
      const auto found = table.find(value);
      if (found == table.end()) return;
      out.insert(out.end(), found->second.begin(), found->second.end());
    };
    gather(crc_table, key.crc);
    gather(md5_table, key.md5);
    gather(sha1_table, key.sha1);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }
};

}  // namespace

std::vector<ContentGroup> build_groups(const std::vector<ContentUnit>& units,
                                       const Dat& dat) {
  std::vector<ContentGroup> groups;
  GroupIndex index;

  auto add_group = [&](ContentGroup group) -> size_t {
    groups.push_back(std::move(group));
    const size_t group_index = groups.size() - 1;
    index.add(group_index, groups[group_index].key, false);
    if (groups[group_index].has_alt) {
      index.add(group_index, groups[group_index].alt_key, true);
    }
    return group_index;
  };

  auto find_or_create = [&](const ContentKey& key) -> size_t {
    const auto candidates = index.candidates(key, false);
    for (size_t group_index : candidates) {
      if (key_compatible(groups[group_index].key, key)) return group_index;
    }
    ContentGroup group;
    group.key = key;
    return add_group(std::move(group));
  };

  for (size_t unit_index = 0; unit_index < units.size(); ++unit_index) {
    const ContentUnit& unit = units[unit_index];
    if (!unit.error().empty()) continue;
    if (unit.is_disc()) continue;  // disc blocks are report-only for now
    const auto& entries = unit.entries();
    for (size_t entry_index = 0; entry_index < entries.size(); ++entry_index) {
      const Entry& entry = entries[entry_index];
      const ContentKey key = key_from_entry(entry);
      if (key.empty()) continue;
      const size_t group_index = find_or_create(key);
      merge_key(groups[group_index].key, key);
      groups[group_index].entries.push_back(
          {static_cast<uint32_t>(unit_index),
           static_cast<uint32_t>(entry_index)});
      index.add(group_index, groups[group_index].key, false);

      if (entry.has_alt) {
        const ContentKey alt = alt_key_from_entry(entry);
        if (!alt.empty()) {
          if (!groups[group_index].has_alt) {
            groups[group_index].has_alt = true;
            groups[group_index].alt_key = alt;
          } else {
            merge_key(groups[group_index].alt_key, alt);
          }
          index.add(group_index, groups[group_index].alt_key, true);
        }
      }
    }
  }

  for (size_t game_index = 0; game_index < dat.games.size(); ++game_index) {
    const Game& game = dat.games[game_index];
    for (size_t rom_index = 0; rom_index < game.roms.size(); ++rom_index) {
      const Rom& rom = game.roms[rom_index];
      if (rom.nodump) continue;
      const ContentKey key = key_from_rom(rom);
      if (key.empty()) continue;

      size_t found = std::numeric_limits<size_t>::max();
      for (size_t group_index : index.candidates(key, false)) {
        if (key_compatible(groups[group_index].key, key)) {
          found = group_index;
          break;
        }
      }
      if (found == std::numeric_limits<size_t>::max()) {
        for (size_t group_index : index.candidates(key, true)) {
          if (groups[group_index].has_alt &&
              key_compatible(groups[group_index].alt_key, key)) {
            found = group_index;
            break;
          }
        }
      }
      if (found == std::numeric_limits<size_t>::max()) {
        ContentGroup group;
        group.key = key;
        found = add_group(std::move(group));
      }
      groups[found].roms.push_back(
          {static_cast<uint32_t>(game_index),
           static_cast<uint32_t>(rom_index)});
    }
  }

  return groups;
}

void compute_dedup(AuditReport& report,
                   const std::vector<ContentGroup>& groups) {
  report.dedup = DedupStats{};
  report.rom_groups.assign(report.dat.games.size(), {});
  for (size_t game_index = 0; game_index < report.dat.games.size(); ++game_index) {
    report.rom_groups[game_index].assign(report.dat.games[game_index].roms.size(),
                                        -1);
  }

  for (size_t group_index = 0; group_index < groups.size(); ++group_index) {
    const ContentGroup& group = groups[group_index];
    for (const RomRef& ref : group.roms) {
      if (ref.game < report.rom_groups.size() &&
          ref.rom < report.rom_groups[ref.game].size()) {
        report.rom_groups[ref.game][ref.rom] = static_cast<int>(group_index);
      }
    }

    const uint64_t bytes = group.key.has_size ? group.key.size : 0;
    if (group.entries.size() > 1) {
      ++report.dedup.groups;
      const size_t extra = group.entries.size() - 1;
      report.dedup.duplicate_entries += extra;
      report.dedup.duplicate_bytes += bytes * extra;

      size_t loose = 0;
      size_t packed = 0;
      for (const EntryRef& ref : group.entries) {
        if (ref.unit < report.units.size() &&
            report.units[ref.unit].is_zip()) {
          ++packed;
        } else {
          ++loose;
        }
      }
      if (loose > 1) report.dedup.reclaimable_bytes += bytes * (loose - 1);
      report.dedup.repack_required_bytes += bytes * packed;
    }
    if (!group.entries.empty() && group.roms.empty()) {
      ++report.dedup.unknown_groups;
    }
  }

  for (size_t game_index = 0; game_index < report.games.size(); ++game_index) {
    GameResult& result = report.games[game_index];
    if (result.status == SetStatus::Correct ||
        result.status == SetStatus::Misnamed) {
      result.fixable = false;
      continue;
    }
    bool fixable = true;
    for (size_t rom_index = 0; rom_index < result.game.roms.size(); ++rom_index) {
      const Rom& rom = result.game.roms[rom_index];
      if (rom.nodump) continue;
      if (!rom.has_checksum()) {
        fixable = false;
        break;
      }
      const int group_index = report.rom_groups[game_index][rom_index];
      if (group_index < 0 ||
          groups[static_cast<size_t>(group_index)].entries.empty()) {
        fixable = false;
        break;
      }
    }
    result.fixable = fixable;
    if (fixable) ++report.dedup.fixable_games;
  }
}

bool entry_path(const std::vector<ContentUnit>& units, const EntryRef& ref,
                std::string& path, bool& in_zip) {
  if (ref.unit >= units.size()) return false;
  const ContentUnit& unit = units[ref.unit];
  const auto& entries = unit.entries();
  if (ref.entry >= entries.size()) return false;
  if (unit.is_disc()) return false;
  in_zip = unit.is_zip();
  if (unit.is_zip()) {
    path = unit.path();
    return true;
  }
  if (unit.is_dir_group()) {
    path = to_utf8(from_utf8(unit.path()) / from_utf8(entries[ref.entry].name));
  } else {
    path = unit.path();
  }
  return true;
}

namespace {

uint32_t crc_from_hex(const std::string& value) {
  return static_cast<uint32_t>(std::strtoul(value.c_str(), nullptr, 16));
}

struct GroupSource {
  std::string path;
  std::string entry;
  bool in_zip = false;
};

bool choose_group_source(const AuditReport& report, size_t group_index,
                         const std::unordered_set<std::string>& protected_paths,
                         GroupSource& source) {
  if (group_index >= report.groups.size()) return false;
  const ContentGroup& group = report.groups[group_index];
  bool have_loose = false;
  bool have_zip = false;
  GroupSource loose;
  GroupSource zipped;
  for (const EntryRef& ref : group.entries) {
    std::string path;
    bool in_zip = false;
    if (!entry_path(report.units, ref, path, in_zip)) continue;
    if (!in_zip && !file_exists(path)) continue;
    GroupSource candidate;
    candidate.path = path;
    candidate.in_zip = in_zip;
    if (in_zip) {
      if (ref.unit >= report.units.size()) continue;
      const auto& entries = report.units[ref.unit].entries();
      if (ref.entry >= entries.size()) continue;
      candidate.entry = entries[ref.entry].name;
      if (!have_zip) {
        zipped = candidate;
        have_zip = true;
      }
      continue;
    }
    if (!have_loose) {
      loose = candidate;
      have_loose = true;
    }
    if (protected_paths.find(path) == protected_paths.end()) {
      source = candidate;
      return true;
    }
  }
  if (have_loose) {
    source = loose;
    return true;
  }
  if (have_zip) {
    source = zipped;
    return true;
  }
  return false;
}

bool build_repack_sources(const AuditReport& report, size_t game_index,
                          const std::unordered_set<std::string>& protected_paths,
                          std::vector<ZipSource>& sources, std::string& error) {
  const Game& game = report.games[game_index].game;
  if (game.roms.empty()) {
    error = "game has no ROMs";
    return false;
  }
  for (size_t rom_index = 0; rom_index < game.roms.size(); ++rom_index) {
    const Rom& rom = game.roms[rom_index];
    if (rom.nodump) continue;
    const int group_index = report.rom_groups[game_index][rom_index];
    if (group_index < 0) {
      error = "no content group for " + rom.name;
      return false;
    }
    GroupSource source;
    if (!choose_group_source(report, static_cast<size_t>(group_index),
                             protected_paths, source)) {
      error = "no source content for " + rom.name;
      return false;
    }
    const ContentGroup& group = report.groups[static_cast<size_t>(group_index)];
    ZipSource zip_source;
    zip_source.name = rom.name;
    if (zip_source.name.empty()) {
      zip_source.name = game.name + "." + std::to_string(rom_index);
    }
    zip_source.path = source.path;
    zip_source.source_entry = source.entry;
    zip_source.has_expected = group.key.has_size && !group.key.crc.empty();
    zip_source.expected_size = group.key.size;
    zip_source.expected_crc = crc_from_hex(group.key.crc);
    zip_source.expected_sha1 = group.key.sha1;
    sources.push_back(std::move(zip_source));
  }
  if (sources.empty()) {
    error = "game has no non-nodump ROMs";
    return false;
  }
  return true;
}

std::string repack_target_for(const AuditReport& report, const Game& game) {
  std::string name = safe_name(game.name);
  if (!ends_with_icase(name, ".zip")) name += ".zip";
  return to_utf8(from_utf8(report.folder) / from_utf8(name));
}

bool group_has_only_zip_sources(
    const AuditReport& report, size_t game_index,
    const std::unordered_set<std::string>& protected_paths) {
  const Game& game = report.games[game_index].game;
  for (size_t rom_index = 0; rom_index < game.roms.size(); ++rom_index) {
    if (game.roms[rom_index].nodump) continue;
    const int group_index = report.rom_groups[game_index][rom_index];
    if (group_index < 0) continue;
    GroupSource source;
    if (choose_group_source(report, static_cast<size_t>(group_index),
                            protected_paths, source) &&
        source.in_zip) {
      return true;
    }
  }
  return false;
}

}  // namespace

FixResult plan_fixes(AuditReport& report, bool prefer_hardlink,
                     bool allow_move, bool allow_repack) {
  FixResult result;
  if (report.groups.empty()) {
    report.fix_result = result;
    return result;
  }

  std::vector<std::vector<std::string>> targets(report.games.size());
  std::vector<bool> repack_blocked(report.games.size(), false);
  std::unordered_set<std::string> protected_paths;
  for (size_t game_index = 0; game_index < report.games.size(); ++game_index) {
    const GameResult& game_result = report.games[game_index];
    const Game& game = game_result.game;
    targets[game_index].resize(game.roms.size());
    const ContentUnit* matched_unit = nullptr;
    if (game_result.status == SetStatus::Bad) {
      matched_unit = find_unit(report, game_result.matched_path);
    }
    for (size_t rom_index = 0; rom_index < game.roms.size(); ++rom_index) {
      if (matched_unit != nullptr && matched_unit->is_zip()) {
        repack_blocked[game_index] = true;
        targets[game_index][rom_index] = target_for(report, game, rom_index);
      } else if (matched_unit != nullptr && matched_unit->is_dir_group()) {
        std::string name = base_name(game_result.roms[rom_index].actual_name);
        if (name.empty()) name = base_name(game.roms[rom_index].name);
        targets[game_index][rom_index] =
            to_utf8(from_utf8(matched_unit->path()) /
                    from_utf8(safe_name(name)));
      } else if (matched_unit != nullptr) {
        targets[game_index][rom_index] = matched_unit->path();
      } else {
        targets[game_index][rom_index] = target_for(report, game, rom_index);
      }
    }

    if (game_result.status == SetStatus::Correct ||
        game_result.status == SetStatus::Misnamed) {
      for (size_t rom_index = 0; rom_index < game_result.roms.size(); ++rom_index) {
        const RomMatch& match = game_result.roms[rom_index];
        if (!match.found) continue;
        for (const ContentUnit& unit : report.units) {
          if (unit.path() != game_result.matched_path) continue;
          if (unit.is_zip()) {
            protected_paths.insert(unit.path());
          } else if (unit.is_dir_group()) {
            protected_paths.insert(
                to_utf8(from_utf8(unit.path()) / from_utf8(match.actual_name)));
          } else {
            protected_paths.insert(unit.path());
          }
          break;
        }
      }
    } else {
      for (const std::string& target : targets[game_index]) {
        protected_paths.insert(target);
      }
    }
  }

  std::unordered_set<std::string> planned_targets;

  for (size_t game_index = 0; game_index < report.games.size(); ++game_index) {
    GameResult& game_result = report.games[game_index];
    if (game_result.status == SetStatus::Correct ||
        game_result.status == SetStatus::Misnamed) {
      continue;
    }
    if (!game_result.fixable) continue;

    const bool bad_zip = repack_blocked[game_index];
    const bool missing_repack =
        allow_repack && game_result.status == SetStatus::Missing &&
        group_has_only_zip_sources(report, game_index, protected_paths);
    if (bad_zip || missing_repack) {
      const std::string target =
          bad_zip ? game_result.matched_path
                  : repack_target_for(report, game_result.game);
      FixAction action;
      action.op = FixOp::Repack;
      action.target = target;
      action.strategy = "repack";
      action.replace = file_exists(target);
      for (size_t rom_index = 0; rom_index < game_result.game.roms.size();
           ++rom_index) {
        if (game_result.game.roms[rom_index].nodump) continue;
        const int group_index = report.rom_groups[game_index][rom_index];
        if (group_index >= 0) {
          action.group_index = static_cast<size_t>(group_index);
          break;
        }
      }
      if (planned_targets.find(target) != planned_targets.end()) {
        action.strategy = "blocked";
        action.error = "target already planned by another game";
        result.actions.push_back(action);
        continue;
      }
      if (!allow_repack) {
        action.strategy = "blocked";
        action.error = "repacking a ZIP requires --repack";
        result.actions.push_back(action);
        continue;
      }
      std::string repack_error;
      if (!build_repack_sources(report, game_index, protected_paths,
                                action.repack_sources, repack_error)) {
        action.strategy = "blocked";
        action.error = "cannot repack: " + repack_error;
        result.actions.push_back(action);
        continue;
      }
      for (const ZipSource& source : action.repack_sources) {
        if (source.has_expected) action.bytes += source.expected_size;
      }
      planned_targets.insert(target);
      result.actions.push_back(action);
      continue;
    }

    for (size_t rom_index = 0; rom_index < game_result.game.roms.size();
         ++rom_index) {
      const Rom& rom = game_result.game.roms[rom_index];
      if (rom.nodump) continue;
      const int group_index = report.rom_groups[game_index][rom_index];
      if (group_index < 0) continue;
      const ContentGroup& group = report.groups[static_cast<size_t>(group_index)];
      const std::string target = targets[game_index][rom_index];
      if (planned_targets.find(target) != planned_targets.end()) {
        FixAction action;
        action.target = target;
        action.bytes = group.key.has_size ? group.key.size : 0;
        action.group_index = static_cast<size_t>(group_index);
        action.expected = group.key;
        action.strategy = "blocked";
        action.error = "target already planned by another game";
        result.actions.push_back(action);
        continue;
      }
      if (file_exists(target)) {
        std::string verify_error;
        if (verify_key(target, group.key, verify_error)) continue;
      }

      std::string source;
      for (const EntryRef& ref : group.entries) {
        std::string path;
        bool in_zip = false;
        if (!entry_path(report.units, ref, path, in_zip)) continue;
        if (in_zip || !file_exists(path) || path == target) continue;
        if (source.empty() ||
            protected_paths.find(path) == protected_paths.end()) {
          source = path;
          if (protected_paths.find(path) == protected_paths.end()) break;
        }
      }

      FixAction action;
      action.target = target;
      action.bytes = group.key.has_size ? group.key.size : 0;
      action.group_index = static_cast<size_t>(group_index);
      action.expected = group.key;
      action.replace = file_exists(target);
      if (source.empty()) {
        action.op = FixOp::Copy;
        action.strategy = "blocked";
        action.error = "no loose source; use --repack to rebuild a ZIP";
        result.actions.push_back(action);
        continue;
      }
      action.source = source;
      if (action.replace) {
        action.op = prefer_hardlink ? FixOp::Hardlink : FixOp::Copy;
        action.strategy = prefer_hardlink ? "replace-hardlink" : "replace-copy";
      } else if (allow_move &&
                 protected_paths.find(source) == protected_paths.end()) {
        action.op = FixOp::Move;
        action.strategy = "move";
      } else {
        action.op = prefer_hardlink ? FixOp::Hardlink : FixOp::Copy;
        action.strategy = prefer_hardlink ? "hardlink" : "copy";
      }
      planned_targets.insert(target);
      result.actions.push_back(action);
    }
  }

  for (size_t group_index = 0; group_index < report.groups.size(); ++group_index) {
    const ContentGroup& group = report.groups[group_index];
    std::vector<size_t> loose_entries;
    for (size_t entry_index = 0; entry_index < group.entries.size(); ++entry_index) {
      std::string path;
      bool in_zip = false;
      if (!entry_path(report.units, group.entries[entry_index], path, in_zip)) {
        continue;
      }
      if (!in_zip) loose_entries.push_back(entry_index);
    }
    if (loose_entries.size() < 2) continue;

    size_t canonical = loose_entries.front();
    for (size_t entry_index : loose_entries) {
      std::string path;
      bool in_zip = false;
      entry_path(report.units, group.entries[entry_index], path, in_zip);
      if (protected_paths.find(path) != protected_paths.end()) {
        std::string verify_error;
        if (verify_key(path, group.key, verify_error)) {
          canonical = entry_index;
          break;
        }
      }
    }

    std::string canonical_path;
    bool canonical_zip = false;
    entry_path(report.units, group.entries[canonical], canonical_path,
               canonical_zip);

    for (size_t entry_index : loose_entries) {
      if (entry_index == canonical) continue;
      std::string path;
      bool in_zip = false;
      entry_path(report.units, group.entries[entry_index], path, in_zip);
      if (planned_targets.find(path) != planned_targets.end()) continue;

      FixAction action;
      action.group_index = group_index;
      action.source = canonical_path;
      action.target = path;
      action.bytes = group.key.has_size ? group.key.size : 0;
      action.expected = group.key;
      if (protected_paths.find(path) != protected_paths.end()) {
        action.op = FixOp::LinkReplace;
        if (!prefer_hardlink) {
          action.strategy = "skipped";
          action.error = "both copies are needed; use --hardlink to reclaim";
        } else {
          action.strategy = "link-replace";
        }
      } else {
        action.op = FixOp::Delete;
        action.strategy = "delete-duplicate";
      }
      result.actions.push_back(action);
    }
  }

  for (const FixAction& action : result.actions) {
    if (action.strategy == "delete-duplicate") {
      result.planned_reclaimed_bytes += action.bytes;
    } else if (action.strategy == "link-replace" &&
               same_filesystem(from_utf8(action.source),
                               from_utf8(action.target).parent_path())) {
      result.planned_reclaimed_bytes += action.bytes;
    }
  }
  result.planned = result.actions.size();
  report.fix_result = result;
  return result;
}

bool apply_fixes(FixResult& result, bool apply, std::vector<std::string>& log,
                 std::string& error) {
  error.clear();
  result.applied = 0;
  result.repacked = 0;
  result.failed = 0;
  result.reclaimed_bytes = 0;
  std::unordered_set<size_t> failed_groups;

  auto fail = [&](FixAction& action, const std::string& message) {
    action.error = message;
    ++result.failed;
    failed_groups.insert(action.group_index);
    log.push_back("error: " + message);
  };

  for (FixAction& action : result.actions) {
    if (action.op != FixOp::Copy && action.op != FixOp::Hardlink &&
        action.op != FixOp::Move) {
      continue;
    }
    if (!action.error.empty()) {
      ++result.failed;
      failed_groups.insert(action.group_index);
      continue;
    }
    if (!apply) {
      log.push_back("would " + std::string(fix_op_name(action.op)) + ": " +
                    action.source + " -> " + action.target + " [" +
                    action.strategy + "]");
      continue;
    }
    const fs::path source = from_utf8(action.source);
    const fs::path target = from_utf8(action.target);
    std::string parent_error;
    if (!ensure_parent(target, parent_error)) {
      fail(action, parent_error);
      continue;
    }

    if (action.op == FixOp::Move) {
      const std::string temp = temp_path_for(target);
      const fs::path temp_path = from_utf8(temp);
      std::string stale_error;
      remove_file(temp_path, stale_error);
      std::string strategy;
      std::string create_error;
      if (!create_link_or_copy(source, temp_path, false, strategy,
                               create_error)) {
        fail(action, "cannot stage move: " + create_error);
        continue;
      }
      std::string verify_error;
      if (!verify_key(temp, action.expected, verify_error)) {
        std::string ignored;
        remove_file(temp_path, ignored);
        fail(action, "verification failed for staged move: " + verify_error);
        continue;
      }
      if (file_exists(action.target)) {
        if (!action.replace) {
          std::string ignored;
          remove_file(temp_path, ignored);
          fail(action, "target already exists: " + action.target);
          continue;
        }
        std::string remove_error;
        if (!remove_file(target, remove_error)) {
          std::string ignored;
          remove_file(temp_path, ignored);
          fail(action, "cannot replace target: " + remove_error);
          continue;
        }
      }
      std::error_code ec;
      fs::rename(temp_path, target, ec);
      if (ec) {
        std::string ignored;
        remove_file(temp_path, ignored);
        fail(action, "cannot install moved file: " + ec.message());
        continue;
      }
      std::string remove_error;
      if (!remove_file(source, remove_error)) {
        fail(action, "moved target but could not remove source: " + remove_error);
        continue;
      }
      action.strategy = "move";
      action.applied = true;
      action.verified = true;
      ++result.applied;
      log.push_back("moved: " + action.source + " -> " + action.target);
      continue;
    }

    if (action.replace) {
      std::string strategy;
      uint64_t reclaimed = 0;
      std::string replace_error;
      if (!replace_with_verified(source, target, action.expected,
                                 action.op == FixOp::Hardlink, strategy,
                                 reclaimed, replace_error)) {
        fail(action, replace_error);
        continue;
      }
      action.strategy = strategy;
      action.applied = true;
      action.verified = true;
      ++result.applied;
      result.reclaimed_bytes += reclaimed;
      log.push_back("replaced: " + action.target + " [" + strategy + "]");
      continue;
    }

    if (file_exists(action.target)) {
      fail(action, "target already exists: " + action.target);
      continue;
    }
    std::string strategy;
    std::string create_error;
    if (!create_link_or_copy(source, target,
                             action.op == FixOp::Hardlink, strategy,
                             create_error)) {
      fail(action, "cannot create target: " + create_error);
      continue;
    }
    std::string verify_error;
    if (!verify_key(to_utf8(target), action.expected, verify_error)) {
      std::string ignored;
      remove_file(target, ignored);
      fail(action, "verification failed: " + verify_error);
      continue;
    }
    action.strategy = strategy;
    action.applied = true;
    action.verified = true;
    ++result.applied;
    log.push_back(std::string(strategy == "hardlink" ? "hardlinked: " : "copied: ") +
                  action.source + " -> " + action.target);
  }

  for (FixAction& action : result.actions) {
    if (action.op != FixOp::Repack) continue;
    if (!action.error.empty()) {
      ++result.failed;
      failed_groups.insert(action.group_index);
      continue;
    }
    if (!apply) {
      log.push_back("would repack: " + action.target + " (" +
                    std::to_string(action.repack_sources.size()) +
                    " entries)");
      continue;
    }
    const fs::path target = from_utf8(action.target);
    std::string parent_error;
    if (!ensure_parent(target, parent_error)) {
      fail(action, parent_error);
      continue;
    }
    const std::string temp = temp_path_for(target);
    const fs::path temp_path = from_utf8(temp);
    std::string stale_error;
    remove_file(temp_path, stale_error);

    std::string write_error;
    if (!zip_write_canonical(temp, action.repack_sources, write_error)) {
      std::string ignored;
      remove_file(temp_path, ignored);
      fail(action, "repack failed: " + write_error);
      continue;
    }
    std::string verify_error;
    if (!zip_verify_sources(temp, action.repack_sources, verify_error)) {
      std::string ignored;
      remove_file(temp_path, ignored);
      fail(action, "repack verification failed: " + verify_error);
      continue;
    }

    const std::string backup = temp_path_for(target) + ".bak";
    const fs::path backup_path = from_utf8(backup);
    std::string backup_stale;
    remove_file(backup_path, backup_stale);
    const bool had_target = file_exists(action.target);
    std::error_code ec;
    if (had_target) {
      fs::rename(target, backup_path, ec);
      if (ec) {
        std::string ignored;
        remove_file(temp_path, ignored);
        fail(action, "cannot stage old ZIP: " + ec.message());
        continue;
      }
    }
    fs::rename(temp_path, target, ec);
    if (ec) {
      if (had_target) {
        std::error_code restore_ec;
        fs::rename(backup_path, target, restore_ec);
      }
      std::string ignored;
      remove_file(temp_path, ignored);
      fail(action, "cannot install repacked ZIP: " + ec.message());
      continue;
    }
    if (had_target) {
      std::string ignored;
      remove_file(backup_path, ignored);
    }
    action.applied = true;
    action.verified = true;
    ++result.applied;
    ++result.repacked;
    log.push_back("repacked: " + action.target + " (" +
                  std::to_string(action.repack_sources.size()) + " entries)");
  }

  for (FixAction& action : result.actions) {
    if (action.op != FixOp::LinkReplace) continue;
    if (action.strategy == "skipped") continue;
    if (!action.error.empty()) {
      ++result.failed;
      failed_groups.insert(action.group_index);
      continue;
    }
    if (failed_groups.find(action.group_index) != failed_groups.end()) {
      fail(action, "skipped after an earlier failure in this group");
      continue;
    }
    if (!apply) {
      log.push_back("would link-replace: " + action.target + " -> " +
                    action.source);
      continue;
    }
    const fs::path source = from_utf8(action.source);
    const fs::path target = from_utf8(action.target);
    if (!file_exists(action.target)) {
      fail(action, "target is not a regular file");
      continue;
    }
    const std::string temp = temp_path_for(target);
    const fs::path temp_path = from_utf8(temp);
    std::string stale_error;
    remove_file(temp_path, stale_error);
    std::string strategy;
    std::string create_error;
    if (!create_link_or_copy(source, temp_path, true, strategy, create_error)) {
      fail(action, "cannot stage link replacement: " + create_error);
      continue;
    }
    std::string verify_error;
    if (!verify_key(temp, action.expected, verify_error)) {
      std::string ignored;
      remove_file(temp_path, ignored);
      fail(action, "verification failed for link replacement: " + verify_error);
      continue;
    }
    std::string remove_error;
    if (!remove_file(target, remove_error)) {
      std::string ignored;
      remove_file(temp_path, ignored);
      fail(action, "cannot remove duplicate: " + remove_error);
      continue;
    }
    std::error_code ec;
    fs::rename(temp_path, target, ec);
    if (ec) {
      std::string copy_error;
      if (!copy_file_to(temp_path, target, copy_error)) {
        fail(action, "cannot install link replacement: " + ec.message() +
                         " (staged copy kept at " + temp + ")");
        continue;
      }
      std::string ignored;
      remove_file(temp_path, ignored);
    }
    action.strategy = strategy;
    action.applied = true;
    action.verified = true;
    ++result.applied;
    if (strategy == "hardlink") result.reclaimed_bytes += action.bytes;
    log.push_back("linked: " + action.target + " -> " + action.source +
                  " [" + strategy + "]");
  }

  for (FixAction& action : result.actions) {
    if (action.op != FixOp::Delete) continue;
    if (!action.error.empty()) {
      ++result.failed;
      continue;
    }
    if (failed_groups.find(action.group_index) != failed_groups.end()) {
      fail(action, "skipped after an earlier failure in this group");
      continue;
    }
    if (!apply) {
      log.push_back("would delete duplicate: " + action.target);
      continue;
    }
    std::string verify_error;
    if (!verify_key(action.source, action.expected, verify_error)) {
      fail(action, "canonical copy failed verification: " + verify_error);
      continue;
    }
    if (!file_exists(action.target)) {
      fail(action, "duplicate is not a regular file");
      continue;
    }
    std::string remove_error;
    if (!remove_file(from_utf8(action.target), remove_error)) {
      fail(action, "cannot delete duplicate: " + remove_error);
      continue;
    }
    action.applied = true;
    action.verified = true;
    ++result.applied;
    result.reclaimed_bytes += action.bytes;
    log.push_back("deleted duplicate: " + action.target);
  }

  return result.failed == 0;
}

}  // namespace dater
