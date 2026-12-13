#include "organizer.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

#include "auditor.h"
#include "common.h"
#include "hash.h"
#include "safe_name.h"

namespace dater {
namespace {

namespace fs = std::filesystem;

std::string base_name(const std::string& value) {
  const size_t slash = value.find_last_of("/\\");
  return slash == std::string::npos ? value : value.substr(slash + 1);
}

const ContentUnit* find_unit(const AuditReport& report,
                             const std::string& path) {
  for (const ContentUnit& unit : report.units) {
    if (unit.path() == path) return &unit;
  }
  return nullptr;
}

bool path_exists(const std::string& path) {
  std::error_code ec;
  return fs::exists(from_utf8(path), ec);
}

bool is_regular_file(const std::string& path) {
  std::error_code ec;
  return fs::is_regular_file(from_utf8(path), ec);
}

bool hash_source(const std::string& path, ContentKey& key, std::string& error) {
  FileHashes hashes;
  if (!hash_file_ex(path, false, true, false, hashes, error)) return false;
  key.has_size = true;
  key.size = hashes.size;
  key.crc = crc32_hex(hashes.crc);
  key.sha1 = hashes.sha1;
  return true;
}

bool verify_key(const std::string& path, const ContentKey& key,
                std::string& error) {
  ContentKey actual;
  if (!hash_source(path, actual, error)) return false;
  if (key.has_size && actual.size != key.size) {
    error = "size mismatch";
    return false;
  }
  if (!key.crc.empty() && actual.crc != key.crc) {
    error = "crc mismatch";
    return false;
  }
  if (!key.sha1.empty() && actual.sha1 != key.sha1) {
    error = "sha1 mismatch";
    return false;
  }
  return true;
}

std::string dat_system_name(const Dat& dat) {
  std::string name = dat.name;
  if (name.empty() && !dat.path.empty()) name = stem(from_utf8(dat.path));
  name = safe_filename(name);
  if (name.empty()) name = "DAT";
  return name;
}

std::string safe_set_name(const std::string& name) {
  std::string safe = safe_filename(name);
  return safe.empty() ? "set" : safe;
}

std::string canonical_file_name(const Game& game, const std::string& source) {
  std::string name = safe_set_name(game.name);
  std::string ext = extension_lower(from_utf8(source));
  if (ext.empty() && !game.roms.empty()) {
    ext = extension_lower(from_utf8(game.roms[0].name));
  }
  return name + ext;
}

std::string rom_name_for_entry(const Game& game, const Entry& entry) {
  const std::string actual = base_name(entry.name);
  for (const Rom& rom : game.roms) {
    if (base_name(rom.name) == actual) return rom.name;
  }
  return entry.name;
}

}  // namespace

const char* organize_status_name(OrganizeStatus status) {
  switch (status) {
    case OrganizeStatus::Planned: return "planned";
    case OrganizeStatus::AlreadyOrganized: return "already_organized";
    case OrganizeStatus::Conflict: return "conflict";
    case OrganizeStatus::MissingSource: return "missing_source";
    case OrganizeStatus::Applied: return "applied";
    case OrganizeStatus::Failed: return "failed";
  }
  return "unknown";
}

OrganizePlan plan_organize(const AuditReport& report, const std::string& root,
                           bool prefer_hardlink, bool allow_move,
                           const std::vector<std::string>* only_paths) {
  std::unordered_set<std::string> allowed;
  if (only_paths != nullptr) {
    allowed.insert(only_paths->begin(), only_paths->end());
  }
  OrganizePlan plan;
  plan.enabled = true;
  plan.root = root;
  plan.system = dat_system_name(report.dat);
  const fs::path destination_root =
      from_utf8(root) / from_utf8(plan.system);
  std::unordered_set<std::string> targets;

  auto add_action = [&](const std::string& game_name, const std::string& source,
                        const std::string& target) {
    OrganizeAction action;
    action.game = game_name;
    action.source = source;
    action.target = target;
    action.op = allow_move ? FixOp::Move
                           : (prefer_hardlink ? FixOp::Hardlink : FixOp::Copy);
    action.strategy = allow_move ? "organize-move"
                                 : (prefer_hardlink ? "organize-hardlink"
                                                    : "organize-copy");
    if (!targets.insert(target).second) {
      action.status = OrganizeStatus::Conflict;
      action.error = "destination already planned by another entry";
      plan.actions.push_back(std::move(action));
      ++plan.conflicts;
      return;
    }
    if (!is_regular_file(source)) {
      action.status = OrganizeStatus::MissingSource;
      action.error = "source is not a regular file";
      plan.actions.push_back(std::move(action));
      ++plan.missing_sources;
      return;
    }
    std::string hash_error;
    if (!hash_source(source, action.expected, hash_error)) {
      action.status = OrganizeStatus::MissingSource;
      action.error = "cannot hash source: " + hash_error;
      plan.actions.push_back(std::move(action));
      ++plan.missing_sources;
      return;
    }
    action.bytes = action.expected.size;
    if (path_exists(target)) {
      if (is_regular_file(target)) {
        std::string verify_error;
        if (verify_key(target, action.expected, verify_error)) {
          action.status = OrganizeStatus::AlreadyOrganized;
          plan.actions.push_back(std::move(action));
          ++plan.already_organized;
          return;
        }
        action.status = OrganizeStatus::Conflict;
        action.error = "destination exists with different content: " +
                       verify_error;
      } else {
        action.status = OrganizeStatus::Conflict;
        action.error = "destination exists and is not a regular file";
      }
      plan.actions.push_back(std::move(action));
      ++plan.conflicts;
      return;
    }
    action.status = OrganizeStatus::Planned;
    plan.planned_bytes += action.bytes;
    plan.actions.push_back(std::move(action));
    ++plan.planned;
  };

  for (const GameResult& result : report.games) {
    if (result.status != SetStatus::Correct &&
        result.status != SetStatus::Misnamed) {
      continue;
    }
    if (only_paths != nullptr &&
        allowed.find(result.matched_path) == allowed.end()) {
      continue;
    }
    const ContentUnit* unit = find_unit(report, result.matched_path);
    if (unit == nullptr || unit->is_disc()) continue;
    const Game& game = result.game;
    if (unit->is_zip()) {
      const std::string target =
          to_utf8(destination_root / from_utf8(safe_set_name(game.name) + ".zip"));
      add_action(game.name, unit->path(), target);
      continue;
    }
    if (unit->is_dir_group()) {
      const std::string dir = safe_set_name(game.name);
      for (const Entry& entry : unit->entries()) {
        const std::string name = safe_filename(base_name(rom_name_for_entry(game, entry)));
        const std::string target = to_utf8(destination_root / from_utf8(dir) /
                                           from_utf8(name));
        const std::string source =
            to_utf8(from_utf8(unit->path()) / from_utf8(entry.name));
        add_action(game.name, source, target);
      }
      continue;
    }
    const std::string target =
        to_utf8(destination_root / from_utf8(canonical_file_name(game, unit->path())));
    add_action(game.name, unit->path(), target);
  }

  std::sort(plan.actions.begin(), plan.actions.end(),
            [](const OrganizeAction& a, const OrganizeAction& b) {
              if (a.game != b.game) return a.game < b.game;
              return a.target < b.target;
            });
  return plan;
}

bool apply_organize(OrganizePlan& plan, bool apply, std::vector<std::string>& log,
                    std::string& error) {
  error.clear();
  FixResult fix;
  std::vector<size_t> indices;
  for (size_t i = 0; i < plan.actions.size(); ++i) {
    OrganizeAction& action = plan.actions[i];
    if (action.status != OrganizeStatus::Planned) continue;
    FixAction fix_action;
    fix_action.op = action.op;
    fix_action.source = action.source;
    fix_action.target = action.target;
    fix_action.bytes = action.bytes;
    fix_action.expected = action.expected;
    fix_action.strategy = action.strategy;
    fix.actions.push_back(std::move(fix_action));
    indices.push_back(i);
  }

  const bool ok = apply_fixes(fix, apply, log, error);
  plan.applied = 0;
  plan.failed = 0;
  plan.applied_bytes = 0;
  for (size_t i = 0; i < indices.size(); ++i) {
    OrganizeAction& action = plan.actions[indices[i]];
    const FixAction& fixed = fix.actions[i];
    action.strategy = fixed.strategy;
    action.error = fixed.error;
    action.applied = fixed.applied;
    action.verified = fixed.verified;
    if (fixed.applied) {
      action.status = OrganizeStatus::Applied;
      ++plan.applied;
      plan.applied_bytes += action.bytes;
    } else if (!fixed.error.empty()) {
      action.status = OrganizeStatus::Failed;
      ++plan.failed;
      if (error.empty()) error = fixed.error;
    }
  }
  return ok;
}

}  // namespace dater
