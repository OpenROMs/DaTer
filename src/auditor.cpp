#include "auditor.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <map>
#include <mutex>
#include <queue>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "common.h"
#include "dater.h"
#include "hash.h"
#include "nlohmann/json.hpp"
#include "safe_name.h"
#include "disc/platform_sniff.h"
#include "format_class.h"
#include "zip.h"

namespace dater {
namespace {

namespace fs = std::filesystem;

class ThreadPool {
 public:
  explicit ThreadPool(unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
      workers_.emplace_back([this] { run(); });
    }
  }

  ~ThreadPool() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    for (auto& worker : workers_) {
      if (worker.joinable()) worker.join();
    }
  }

  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;

  void submit(std::function<void()> task) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      tasks_.push_back(std::move(task));
      ++pending_;
    }
    wake_.notify_one();
  }

  void wait() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [this] { return pending_ == 0; });
  }

 private:
  void run() {
    while (true) {
      std::function<void()> task;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
        if (tasks_.empty()) {
          if (stop_) return;
          continue;
        }
        task = std::move(tasks_.front());
        tasks_.pop_front();
      }
      try {
        task();
      } catch (...) {
        // A failing task must not take down the worker; the owning unit
        // records its own error string.
      }
      {
        std::lock_guard<std::mutex> lock(mutex_);
        --pending_;
        if (pending_ == 0) idle_.notify_all();
      }
    }
  }

  std::vector<std::thread> workers_;
  std::deque<std::function<void()>> tasks_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable idle_;
  size_t pending_ = 0;
  bool stop_ = false;
};

enum class KeyKind { Crc, Md5, Sha1 };

bool names_equal(const std::string& a, const std::string& b) {
  return lower_ascii(trim(a)) == lower_ascii(trim(b));
}

std::string entry_key(const Entry& entry, KeyKind kind) {
  switch (kind) {
    case KeyKind::Md5: return entry.md5;
    case KeyKind::Sha1: return entry.sha1;
    case KeyKind::Crc: break;
  }
  return crc32_hex(entry.crc);
}

std::string rom_key(const Rom& rom, KeyKind kind) {
  switch (kind) {
    case KeyKind::Md5: return rom.md5;
    case KeyKind::Sha1: return rom.sha1;
    case KeyKind::Crc: break;
  }
  return rom.crc;
}

std::string entry_alt_key(const Entry& entry, KeyKind kind) {
  switch (kind) {
    case KeyKind::Md5: return entry.alt_md5;
    case KeyKind::Sha1: return entry.alt_sha1;
    case KeyKind::Crc: break;
  }
  return crc32_hex(entry.alt_crc);
}

bool select_key(const Game& game, const AuditOptions& options, KeyKind& kind) {
  bool have_required = false;
  bool all_sha1 = options.hash_sha1;
  bool all_md5 = options.hash_md5;
  bool all_crc = true;
  for (const auto& rom : game.roms) {
    if (rom.nodump) continue;
    have_required = true;
    if (rom.sha1.empty()) all_sha1 = false;
    if (rom.md5.empty()) all_md5 = false;
    if (rom.crc.empty()) all_crc = false;
  }
  if (!have_required) return false;
  if (all_sha1) {
    kind = KeyKind::Sha1;
    return true;
  }
  if (all_md5) {
    kind = KeyKind::Md5;
    return true;
  }
  if (all_crc) {
    kind = KeyKind::Crc;
    return true;
  }
  return false;
}

std::string base_name(const std::string& value) {
  const size_t slash = value.find_last_of("/\\");
  return slash == std::string::npos ? value : value.substr(slash + 1);
}

bool entry_matches(const Entry& entry, const Rom& rom, KeyKind kind,
                   bool& via_alt) {
  via_alt = false;
  if ((!rom.has_size || entry.size == rom.size) &&
      entry_key(entry, kind) == rom_key(rom, kind)) {
    return true;
  }
  if (!entry.has_alt) return false;
  if (rom.has_size && entry.alt_size != rom.size) return false;
  if (entry_alt_key(entry, kind) != rom_key(rom, kind)) return false;
  via_alt = true;
  return true;
}

bool verify_unit(const ContentUnit& unit, const Game& game, KeyKind kind,
                 std::vector<RomMatch>& matches) {
  const auto& entries = unit.entries();
  std::vector<bool> used(entries.size(), false);
  matches.clear();
  matches.resize(game.roms.size());
  for (size_t i = 0; i < game.roms.size(); ++i) {
    const Rom& rom = game.roms[i];
    RomMatch& match = matches[i];
    match.expected = rom;
    if (rom.nodump) continue;
    for (size_t j = 0; j < entries.size(); ++j) {
      if (used[j]) continue;
      bool via_alt = false;
      if (!entry_matches(entries[j], rom, kind, via_alt)) continue;
      used[j] = true;
      match.found = true;
      match.via_alt = via_alt;
      match.actual_name = entries[j].name;
      match.actual_size = entries[j].size;
      match.actual_crc = crc32_hex(entries[j].crc);
      match.actual_md5 = entries[j].md5;
      match.actual_sha1 = entries[j].sha1;
      break;
    }
    if (!match.found) return false;
  }
  return true;
}

bool unit_name_matches(const ContentUnit& unit, const Game& game) {
  if (names_equal(unit.set_name(), game.name)) return true;
  const auto& entries = unit.entries();
  if (!unit.is_zip() && !unit.is_dir_group() && entries.size() == 1 &&
      !game.roms.empty()) {
    return names_equal(base_name(entries[0].name), base_name(game.roms[0].name));
  }
  return false;
}

std::string suggested_target(const ContentUnit& unit, const Game& game) {
  if (unit.is_zip()) return safe_filename(game.name) + ".zip";
  if (unit.is_dir_group()) return safe_filename(game.name);
  if (!game.roms.empty() && !game.roms[0].name.empty()) {
    return safe_filename(base_name(game.roms[0].name));
  }
  return safe_filename(game.name) + extension_lower(from_utf8(unit.path()));
}

void describe_mismatch(const ContentUnit& unit, const Game& game,
                       std::vector<RomMatch>& matches) {
  const auto& entries = unit.entries();
  matches.clear();
  matches.resize(game.roms.size());
  for (size_t i = 0; i < game.roms.size(); ++i) {
    RomMatch& match = matches[i];
    match.expected = game.roms[i];
    if (game.roms[i].nodump) continue;
    const Entry* candidate = nullptr;
    for (const auto& entry : entries) {
      if (names_equal(base_name(entry.name), base_name(game.roms[i].name))) {
        candidate = &entry;
        break;
      }
    }
    if (candidate == nullptr && entries.size() == 1) {
      candidate = &entries.front();
    }
    if (candidate == nullptr && entries.empty()) continue;
    if (candidate != nullptr) {
      match.actual_name = candidate->name;
      match.actual_size = candidate->size;
      match.actual_crc = crc32_hex(candidate->crc);
      match.actual_md5 = candidate->md5;
      match.actual_sha1 = candidate->sha1;
    }
  }
}

std::string mismatch_detail(const std::vector<RomMatch>& matches) {
  for (const auto& match : matches) {
    if (match.expected.crc.empty()) continue;
    const std::string actual = match.actual_crc.empty() ? "(missing)" : match.actual_crc;
    if (actual != match.expected.crc) {
      return "\"" + base_name(match.expected.name) + "\" expected crc " +
             match.expected.crc + ", found " + actual;
    }
  }
  return "checksum mismatch";
}

struct Index {
  std::unordered_map<std::string, std::vector<size_t>> crc;
  std::unordered_map<std::string, std::vector<size_t>> md5;
  std::unordered_map<std::string, std::vector<size_t>> sha1;
  std::unordered_map<std::string, std::vector<size_t>> alt_crc;
  std::unordered_map<std::string, std::vector<size_t>> alt_md5;
  std::unordered_map<std::string, std::vector<size_t>> alt_sha1;

  void add(const ContentUnit& unit, size_t unit_index) {
    for (const auto& entry : unit.entries()) {
      crc[crc32_hex(entry.crc)].push_back(unit_index);
      if (!entry.md5.empty()) md5[entry.md5].push_back(unit_index);
      if (!entry.sha1.empty()) sha1[entry.sha1].push_back(unit_index);
      if (!entry.has_alt) continue;
      alt_crc[crc32_hex(entry.alt_crc)].push_back(unit_index);
      if (!entry.alt_md5.empty()) alt_md5[entry.alt_md5].push_back(unit_index);
      if (!entry.alt_sha1.empty()) alt_sha1[entry.alt_sha1].push_back(unit_index);
    }
  }

  std::vector<size_t> lookup(const std::string& key, KeyKind kind) const {
    const auto& table = kind == KeyKind::Md5 ? md5 : (kind == KeyKind::Sha1 ? sha1 : crc);
    const auto& alt_table =
        kind == KeyKind::Md5 ? alt_md5 : (kind == KeyKind::Sha1 ? alt_sha1 : alt_crc);
    std::vector<size_t> out;
    const auto found = table.find(key);
    if (found != table.end()) out.insert(out.end(), found->second.begin(), found->second.end());
    const auto alt_found = alt_table.find(key);
    if (alt_found != alt_table.end()) {
      out.insert(out.end(), alt_found->second.begin(), alt_found->second.end());
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }
};

bool collect_units(const fs::path& root, bool recursive,
                   std::vector<ContentUnit>& units,
                   std::vector<std::string>& disc_paths, std::string& error) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    error = "ROM folder not found: " + to_utf8(root);
    return false;
  }

  std::vector<fs::path> files;
  if (recursive) {
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
      if (ec) {
        ec.clear();
        continue;
      }
      if (it->is_regular_file(ec)) files.push_back(it->path());
    }
  } else {
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
      if (ec) {
        ec.clear();
        continue;
      }
      if (it->is_regular_file(ec)) files.push_back(it->path());
    }
  }

  std::map<std::string, std::vector<fs::path>> directory_groups;
  for (const auto& file : files) {
    const std::string relative = to_utf8(fs::relative(file, root, ec));
    if (classify_format(relative) == ContentFormat::Disc) {
      disc_paths.push_back(relative);
      std::string disc_error;
      if (!is_gamecube_iso(to_utf8(file), disc_error)) continue;
      Unit unit;
      unit.path = to_utf8(file);
      unit.relative = relative;
      unit.set_name = stem(file);
      unit.is_disc = true;
      Entry entry;
      entry.name = basename(file);
      unit.entries.push_back(std::move(entry));
      units.emplace_back(std::move(unit));
      continue;
    }
    const std::string ext = extension_lower(file);
    if (ext == ".zip") {
      Unit unit;
      unit.path = to_utf8(file);
      unit.relative = relative;
      unit.is_zip = true;
      unit.set_name = stem(file);
      units.emplace_back(std::move(unit));
      continue;
    }
    fs::path parent = file.parent_path();
    if (parent == root) {
      Unit unit;
      unit.path = to_utf8(file);
      unit.relative = relative;
      unit.set_name = stem(file);
      Entry entry;
      entry.name = basename(file);
      unit.entries.push_back(std::move(entry));
      units.emplace_back(std::move(unit));
    } else {
      directory_groups[to_utf8(fs::relative(parent, root, ec))].push_back(file);
    }
  }

  for (auto& group : directory_groups) {
    Unit unit;
    const fs::path directory = root / from_utf8(group.first);
    unit.path = to_utf8(directory);
    unit.relative = group.first;
    unit.is_dir_group = true;
    unit.set_name = to_utf8(directory.filename());
    for (const auto& file : group.second) {
      Entry entry;
      entry.name = basename(file);
      unit.entries.push_back(std::move(entry));
    }
    units.emplace_back(std::move(unit));
  }

  // Keep output deterministic regardless of directory iteration order.
  std::sort(units.begin(), units.end(),
            [](const ContentUnit& a, const ContentUnit& b) {
              return a.relative() < b.relative();
            });
  std::sort(disc_paths.begin(), disc_paths.end());
  return true;
}

void hash_unit(Unit& unit, const AuditOptions& options) {
  if (unit.is_zip) {
    std::vector<ZipEntryMeta> meta;
    std::string error;
    if (!zip_list_meta(unit.path, meta, error)) {
      unit.error = error;
      return;
    }
    unit.entries.clear();
    for (const auto& item : meta) {
      if (item.is_dir) continue;
      Entry entry;
      entry.name = item.name;
      entry.size = item.size;
      entry.crc = item.crc;
      unit.entries.push_back(std::move(entry));
    }
    if ((options.hash_md5 || options.hash_sha1 || options.dedup) &&
        !zip_hash_entries(unit.path, meta, options.hash_md5, options.hash_sha1,
                          error, options.dedup)) {
      unit.error = error;
      return;
    }
    if (options.hash_md5 || options.hash_sha1 || options.dedup) {
      size_t index = 0;
      for (const auto& item : meta) {
        if (item.is_dir) continue;
        Entry& entry = unit.entries[index++];
        entry.md5 = item.md5;
        entry.sha1 = item.sha1;
        entry.header_type = item.header_type;
        entry.header_len = item.header_len;
        entry.has_alt = item.has_alt;
        entry.alt_size = item.alt_size;
        entry.alt_crc = item.alt_crc;
        entry.alt_md5 = item.alt_md5;
        entry.alt_sha1 = item.alt_sha1;
      }
    }
    return;
  }

  for (auto& entry : unit.entries) {
    const fs::path path = unit.is_dir_group
                              ? from_utf8(unit.path) / from_utf8(entry.name)
                              : from_utf8(unit.path);
    FileHashes hashes;
    std::string error;
    if (!hash_file_ex(to_utf8(path), options.hash_md5, options.hash_sha1,
                      options.dedup, hashes, error)) {
      unit.error = error;
      return;
    }
    entry.size = hashes.size;
    entry.crc = hashes.crc;
    entry.md5 = hashes.md5;
    entry.sha1 = hashes.sha1;
    entry.header_type = hashes.header_type;
    entry.header_len = hashes.header_len;
    entry.has_alt = hashes.has_alt;
    entry.alt_size = hashes.alt_size;
    entry.alt_crc = hashes.alt_crc;
    entry.alt_md5 = hashes.alt_md5;
    entry.alt_sha1 = hashes.alt_sha1;
  }
}

void match_game(const Game& game, const AuditOptions& options, const Index& index,
                const std::vector<ContentUnit>& units,
                std::vector<std::atomic<bool>>& used, GameResult& result) {
  result = GameResult{};
  result.game = game;

  KeyKind kind = KeyKind::Crc;
  if (!select_key(game, options, kind)) {
    result.status = SetStatus::Missing;
    result.detail = game.roms.empty() ? "DAT entry has no ROMs"
                                      : "no usable checksum in DAT entry";
    return;
  }

  const Rom* anchor = nullptr;
  for (const auto& rom : game.roms) {
    if (!rom.nodump) {
      anchor = &rom;
      break;
    }
  }
  if (anchor == nullptr) {
    result.status = SetStatus::Missing;
    result.detail = "DAT entry only contains nodump ROMs";
    return;
  }
  const auto candidates = index.lookup(rom_key(*anchor, kind), kind);
  if (!candidates.empty()) {
    for (size_t unit_index : candidates) {
      const ContentUnit& unit = units[unit_index];
      if (!unit.error().empty()) continue;
      std::vector<RomMatch> matches;
      if (!verify_unit(unit, game, kind, matches)) continue;
      used[unit_index].store(true);
      result.roms = std::move(matches);
      result.matched_path = unit.path();
      result.matched_name = unit.set_name();
      if (unit_name_matches(unit, game)) {
        result.status = SetStatus::Correct;
        result.detail = unit.is_zip() ? "archive matches" : "file matches";
      } else {
        result.status = SetStatus::Misnamed;
        result.suggested_name = suggested_target(unit, game);
        result.detail = "checksums match; found as \"" + unit.set_name() + "\"";
        if (!result.suggested_name.empty()) {
          result.detail += ", rename to \"" + result.suggested_name + "\"";
        }
      }
      return;
    }
  }

  for (size_t unit_index = 0; unit_index < units.size(); ++unit_index) {
    const ContentUnit& unit = units[unit_index];
    if (!unit.error().empty()) continue;
    if (!unit_name_matches(unit, game)) continue;
    used[unit_index].store(true);
    result.status = SetStatus::Bad;
    result.matched_path = unit.path();
    result.matched_name = unit.set_name();
    describe_mismatch(unit, game, result.roms);
    result.detail = mismatch_detail(result.roms);
    return;
  }

  result.status = SetStatus::Missing;
  result.detail = "no matching file found";
  result.roms.resize(game.roms.size());
  for (size_t i = 0; i < game.roms.size(); ++i) result.roms[i].expected = game.roms[i];
}

std::string chd_stem(const std::string& path) {
  return lower_ascii(stem(from_utf8(path)));
}

std::string disk_key(const std::string& name) {
  std::string value = lower_ascii(trim(name));
  if (ends_with_icase(value, ".chd")) value.resize(value.size() - 4);
  return value;
}

std::string disk_file_name(const std::string& name) {
  std::string value = basename(from_utf8(trim(name)));
  if (!ends_with_icase(value, ".chd")) value += ".chd";
  return value;
}

ChdStatus chd_status_for(ChdReadResult result) {
  switch (result) {
    case ChdReadResult::NotChd: return ChdStatus::NotChd;
    case ChdReadResult::Truncated: return ChdStatus::Truncated;
    case ChdReadResult::UnsupportedVersion: return ChdStatus::UnsupportedVersion;
    case ChdReadResult::IoError: return ChdStatus::IoError;
    case ChdReadResult::Ok: break;
  }
  return ChdStatus::Unmatched;
}

std::vector<ChdFileInfo> inspect_chd_files(
    const std::vector<std::string>& disc_paths, const fs::path& root,
    const Dat& dat) {
  struct DiskRef {
    const Game* game = nullptr;
    const Disk* disk = nullptr;
  };
  std::unordered_map<std::string, std::vector<DiskRef>> by_sha1;
  std::unordered_map<std::string, std::vector<DiskRef>> by_name;
  for (const Game& game : dat.games) {
    for (const Disk& disk : game.disks) {
      const DiskRef ref{&game, &disk};
      if (!disk.sha1.empty()) by_sha1[lower_ascii(disk.sha1)].push_back(ref);
      const std::string key = disk_key(disk.name);
      if (!key.empty()) by_name[key].push_back(ref);
    }
  }

  auto choose = [](const std::vector<DiskRef>& refs,
                   const std::string& file_stem) -> const DiskRef* {
    if (refs.empty()) return nullptr;
    for (const DiskRef& ref : refs) {
      if (disk_key(ref.disk->name) == file_stem) return &ref;
    }
    return &refs.front();
  };

  std::vector<ChdFileInfo> out;
  for (const std::string& relative : disc_paths) {
    if (!ends_with_icase(relative, ".chd")) continue;
    ChdFileInfo info;
    info.relative = relative;
    info.path = to_utf8(root / from_utf8(relative));
    ChdHeader header;
    const ChdReadResult result = read_chd_header(info.path, header, info.error);
    info.version = header.version;
    info.header_length = header.header_length;
    info.sha1 = header.sha1;
    info.status = chd_status_for(result);
    if (result != ChdReadResult::Ok) {
      out.push_back(std::move(info));
      continue;
    }

    const std::string file_stem = chd_stem(relative);
    const auto sha = by_sha1.find(lower_ascii(info.sha1));
    if (sha != by_sha1.end()) {
      const DiskRef* ref = choose(sha->second, file_stem);
      if (ref != nullptr) {
        info.matched_game = ref->game->name;
        info.matched_name = basename(from_utf8(relative));
        if (disk_key(ref->disk->name) == file_stem) {
          info.status = ChdStatus::Matched;
        } else {
          info.status = ChdStatus::Misnamed;
          info.suggested_name = disk_file_name(ref->disk->name);
        }
      }
    } else {
      const auto byName = by_name.find(file_stem);
      if (byName != by_name.end()) {
        const DiskRef* ref = choose(byName->second, file_stem);
        if (ref != nullptr) {
          info.status = ChdStatus::Mismatched;
          info.expected_sha1 = ref->disk->sha1;
          info.matched_game = ref->game->name;
          info.matched_name = basename(from_utf8(relative));
        }
      }
    }
    out.push_back(std::move(info));
  }
  return out;
}

std::vector<PlatformHintInfo> collect_platform_hints(
    const AuditReport& report) {
  const fs::path root = from_utf8(report.folder);
  std::unordered_set<std::string> seen;
  std::vector<PlatformHintInfo> out;
  auto add = [&](const std::string& relative, const fs::path& path) {
    if (!seen.insert(relative).second) return;
    const auto hint = sniff_platform(to_utf8(path));
    if (hint) out.push_back({relative, *hint});
  };

  for (const ContentUnit& unit : report.units) {
    if (unit.is_zip()) continue;
    if (unit.is_dir_group()) {
      for (const Entry& entry : unit.entries()) {
        const std::string relative = unit.relative() + "/" + entry.name;
        add(relative, from_utf8(unit.path()) / from_utf8(entry.name));
      }
    } else {
      add(unit.relative(), from_utf8(unit.path()));
    }
  }
  for (const std::string& relative : report.disc_paths) {
    add(relative, root / from_utf8(relative));
  }
  std::sort(out.begin(), out.end(),
            [](const PlatformHintInfo& a, const PlatformHintInfo& b) {
              return a.path < b.path;
            });
  return out;
}

unsigned resolve_threads(unsigned requested) {
  if (requested > 0) return requested;
  const unsigned detected = std::thread::hardware_concurrency();
  return detected == 0 ? 1 : detected;
}

}  // namespace

const char* status_name(SetStatus status) {
  switch (status) {
    case SetStatus::Correct: return "correct";
    case SetStatus::Misnamed: return "misnamed";
    case SetStatus::Bad: return "bad";
    case SetStatus::Missing: return "missing";
  }
  return "unknown";
}

const char* status_label(SetStatus status) {
  switch (status) {
    case SetStatus::Correct: return "CORRECT";
    case SetStatus::Misnamed: return "MISNAMED";
    case SetStatus::Bad: return "BAD";
    case SetStatus::Missing: return "MISSING";
  }
  return "UNKNOWN";
}

const char* chd_status_name(ChdStatus status) {
  switch (status) {
    case ChdStatus::Matched: return "matched";
    case ChdStatus::Misnamed: return "misnamed";
    case ChdStatus::Mismatched: return "mismatched";
    case ChdStatus::Unmatched: return "unmatched";
    case ChdStatus::UnsupportedVersion: return "unsupported_version";
    case ChdStatus::NotChd: return "not_chd";
    case ChdStatus::Truncated: return "truncated";
    case ChdStatus::IoError: return "io_error";
  }
  return "io_error";
}

bool scan_units(const std::string& folder, const AuditOptions& options,
                std::vector<ContentUnit>& units,
                std::vector<std::string>& disc_paths, unsigned& threads_used,
                std::string& error) {
  error.clear();
  units.clear();
  disc_paths.clear();
  const fs::path root = from_utf8(folder);
  if (!collect_units(root, options.recursive, units, disc_paths, error)) {
    return false;
  }
  const unsigned threads = resolve_threads(options.threads);
  threads_used = threads;
  ThreadPool pool(threads);
  for (auto& unit : units) {
    Unit* whole = unit.as_whole_file();
    if (whole == nullptr) continue;
    pool.submit([whole, &options] { hash_unit(*whole, options); });
  }
  pool.wait();
  return true;
}

bool audit_scanned(const Dat& dat, const std::string& folder,
                   const AuditOptions& options,
                   const std::vector<ContentUnit>& units,
                   const std::vector<std::string>& disc_paths,
                   unsigned threads_used, AuditReport& report,
                   std::string& error) {
  error.clear();
  report = AuditReport{};
  report.dat = dat;
  report.folder = folder;
  report.options = options;
  report.threads_used = threads_used;
  report.disc_paths = disc_paths;

  Index index;
  for (size_t i = 0; i < units.size(); ++i) {
    if (units[i].error().empty()) index.add(units[i], i);
  }

  std::vector<std::atomic<bool>> used(units.size());
  for (auto& flag : used) flag.store(false);

  // Disk-only DAT entries are handled by the CHD section; matching them as
  // ROM sets would report every MAME disk as a missing cartridge set.
  std::vector<size_t> game_indices;
  for (size_t i = 0; i < report.dat.games.size(); ++i) {
    const Game& game = report.dat.games[i];
    if (game.roms.empty() && !game.disks.empty()) continue;
    game_indices.push_back(i);
  }
  report.games.resize(game_indices.size());
  {
    ThreadPool pool(threads_used);
    for (size_t slot = 0; slot < game_indices.size(); ++slot) {
      const size_t i = game_indices[slot];
      pool.submit([&, i, slot] {
        match_game(report.dat.games[i], options, index, units, used,
                   report.games[slot]);
      });
    }
    pool.wait();
  }

  for (const auto& result : report.games) {
    switch (result.status) {
      case SetStatus::Correct: ++report.correct; break;
      case SetStatus::Misnamed: ++report.misnamed; break;
      case SetStatus::Bad: ++report.bad; break;
      case SetStatus::Missing: ++report.missing; break;
    }
  }

  for (size_t i = 0; i < units.size(); ++i) {
    if (used[i].load()) continue;
    report.unknown_paths.push_back(units[i].relative());
  }
  std::sort(report.unknown_paths.begin(), report.unknown_paths.end());

  report.units = units;
  for (const ContentUnit& unit : report.units) {
    if (!unit.is_disc()) continue;
    GameCubeInfo info;
    std::string gc_error;
    if (read_gamecube(unit.path(), info, gc_error)) {
      info.relative = unit.relative();
      if (populate_gamecube_blocks(unit.path(), kDefaultGameCubeBlockSize,
                                   info.blocks, gc_error)) {
        info.blocks.relative() = unit.relative();
        info.block_summary = summarize_blocks(info.blocks);
      } else {
        info.error = gc_error;
      }
    } else {
      info.path = unit.path();
      info.relative = unit.relative();
      info.error = gc_error;
    }
    report.gamecube.push_back(std::move(info));
  }
  const fs::path root = from_utf8(folder);
  report.chd = inspect_chd_files(report.disc_paths, root, report.dat);
  report.platform_hints = collect_platform_hints(report);
  report.groups = build_groups(report.units, report.dat);
  compute_dedup(report, report.groups);
  return true;
}

bool audit(const std::string& dat_path, const std::string& folder,
           const AuditOptions& options, AuditReport& report,
           std::string& error) {
  error.clear();
  report = AuditReport{};
  Dat dat;
  if (!parse_dat_file(dat_path, dat, error)) return false;
  std::vector<ContentUnit> units;
  std::vector<std::string> disc_paths;
  unsigned threads_used = 1;
  if (!scan_units(folder, options, units, disc_paths, threads_used, error)) {
    return false;
  }
  return audit_scanned(dat, folder, options, units, disc_paths, threads_used,
                       report, error);
}

std::string render_text(const AuditReport& report) {
  std::ostringstream out;
  out << "DaTer " << DATER_VERSION << " - DAT audit\n";
  out << "DAT:    " << report.dat.path;
  if (!report.dat.name.empty()) {
    out << " (" << report.dat.name;
    if (!report.dat.version.empty()) out << " v" << report.dat.version;
    out << ")";
  }
  out << "\n";
  out << "Folder: " << report.folder << "\n";
  out << "Threads: " << report.threads_used << "  md5: "
      << (report.options.hash_md5 ? "on" : "off") << "  sha1: "
      << (report.options.hash_sha1 ? "on" : "off") << "\n\n";

  size_t name_width = 3;
  for (const auto& result : report.games) {
    name_width = std::max(name_width, result.game.name.size());
  }
  name_width = std::min<size_t>(name_width, 40);

  out << std::left << std::setw(10) << "STATUS" << std::setw(name_width + 2)
      << "SET" << std::setw(7) << "FILES" << "DETAIL\n";
  out << std::string(10 + name_width + 2 + 7, '-') << "\n";
  for (const auto& result : report.games) {
    std::string name = result.game.name;
    if (name.size() > name_width) name = name.substr(0, name_width - 1) + "~";
    out << std::left << std::setw(10) << status_label(result.status)
        << std::setw(name_width + 2) << name << std::setw(7)
        << result.game.roms.size() << result.detail << "\n";
  }
  out << "\nSummary: " << report.total() << " sets - " << report.correct
      << " correct, " << report.misnamed << " misnamed, " << report.bad
      << " bad, " << report.missing << " missing; " << report.unknown_paths.size()
      << " unknown file(s)\n";
  out << "Dedup: " << report.dedup.groups << " duplicate group(s), "
      << report.dedup.duplicate_entries << " duplicate entr"
      << (report.dedup.duplicate_entries == 1 ? "y" : "ies") << ", "
      << report.dedup.duplicate_bytes << " duplicate bytes; "
      << report.dedup.reclaimable_bytes << " reclaimable, "
      << report.dedup.repack_required_bytes << " require repack; "
      << report.dedup.fixable_games << " fixable set(s)\n";
  for (const auto& path : report.unknown_paths) {
    out << "  unknown: " << path << "\n";
  }
  if (!report.disc_paths.empty()) {
    std::unordered_map<std::string, const GameCubeInfo*> gamecube_by_path;
    for (const GameCubeInfo& info : report.gamecube) {
      gamecube_by_path[info.relative] = &info;
    }
    std::unordered_map<std::string, const ChdFileInfo*> chd_by_path;
    for (const ChdFileInfo& info : report.chd) {
      chd_by_path[info.relative] = &info;
    }
    out << "Disc images detected: " << report.disc_paths.size() << "\n";
    for (const auto& path : report.disc_paths) {
      const auto gamecube = gamecube_by_path.find(path);
      if (gamecube != gamecube_by_path.end()) {
        const GameCubeInfo& info = *gamecube->second;
        out << "  gamecube (read-only): " << path;
        if (!info.error.empty()) {
          out << " error: " << info.error;
        } else {
          out << " (" << info.files.size() << " files, "
              << info.block_summary.count << " blocks, "
              << info.block_summary.dedup_potential_bytes
              << " bytes duplicate potential)";
        }
        out << "\n";
        continue;
      }
      const auto chd = chd_by_path.find(path);
      if (chd != chd_by_path.end()) {
        const ChdFileInfo& info = *chd->second;
        out << "  chd (read-only";
        if (info.version != 0) out << ", v" << info.version;
        out << ", " << chd_status_name(info.status) << "): " << path;
        if (!info.matched_game.empty()) {
          out << " [" << info.matched_game << "]";
        }
        if (!info.error.empty()) out << " error: " << info.error;
        out << "\n";
        continue;
      }
      out << "  disc (not yet supported): " << path << "\n";
    }
  }
  if (!report.platform_hints.empty()) {
    out << "\nPlatform hints: " << report.platform_hints.size() << "\n";
    for (const PlatformHintInfo& info : report.platform_hints) {
      out << "  " << platform_hint_label(info.platform) << ": " << info.path
          << "\n";
    }
  }
  if (report.organize.enabled) {
    out << "\nOrganize plan: " << report.organize.planned << " planned, "
        << report.organize.already_organized << " already organized, "
        << report.organize.conflicts << " conflict(s), "
        << report.organize.missing_sources << " missing source(s), "
        << report.organize.planned_bytes << " byte(s)\n";
    for (const OrganizeAction& action : report.organize.actions) {
      out << "  [" << organize_status_name(action.status) << "] "
          << action.game << ": " << action.source << " -> " << action.target;
      if (!action.error.empty()) out << " (" << action.error << ")";
      out << "\n";
    }
  }
  if (!report.fix_result.actions.empty()) {
    out << "\nFix plan: " << report.fix_result.planned << " action(s), "
        << report.fix_result.planned_reclaimed_bytes << " bytes planned";
    if (report.fix_result.applied > 0 || report.fix_result.failed > 0) {
      out << ", " << report.fix_result.reclaimed_bytes << " bytes reclaimed";
      if (report.fix_result.repacked > 0) {
        out << ", " << report.fix_result.repacked << " repacked";
      }
      out << ", " << report.fix_result.failed << " failure(s)";
    }
    out << "\n";
    for (const auto& action : report.fix_result.actions) {
      out << "  " << fix_op_name(action.op) << " " << action.source << " -> "
          << action.target << " [" << action.strategy << "]";
      if (!action.error.empty()) out << " error: " << action.error;
      out << "\n";
    }
  }
  return out.str();
}

std::string render_json(const AuditReport& report) {
  using nlohmann::json;
  json root;
  root["tool"] = "dater";
  root["version"] = DATER_VERSION;
  root["dat"] = {{"path", report.dat.path},
                 {"name", report.dat.name},
                 {"description", report.dat.description},
                 {"version", report.dat.version}};
  root["folder"] = report.folder;
  root["options"] = {{"md5", report.options.hash_md5},
                     {"sha1", report.options.hash_sha1},
                     {"dedup", report.options.dedup},
                     {"hardlink", report.options.hardlink},
                     {"move", report.options.move},
                     {"repack", report.options.repack},
                     {"threads", report.threads_used}};
  root["stats"] = {{"total", report.total()},
                   {"correct", report.correct},
                   {"misnamed", report.misnamed},
                   {"bad", report.bad},
                   {"missing", report.missing},
                   {"unknown", report.unknown_paths.size()}};
  root["dedup"] = {
      {"groups", report.dedup.groups},
      {"duplicate_entries", report.dedup.duplicate_entries},
      {"duplicate_bytes", report.dedup.duplicate_bytes},
      {"reclaimable_bytes", report.dedup.reclaimable_bytes},
      {"repack_required_bytes", report.dedup.repack_required_bytes},
      {"unknown_groups", report.dedup.unknown_groups},
      {"fixable_games", report.dedup.fixable_games}};

  json games = json::array();
  for (const auto& result : report.games) {
    json game = {{"name", result.game.name},
                 {"description", result.game.description},
                 {"status", status_name(result.status)},
                 {"fixable", result.fixable},
                 {"detail", result.detail}};
    game["matched_path"] = result.matched_path.empty() ? json(nullptr)
                                                       : json(result.matched_path);
    game["matched_name"] = result.matched_name.empty() ? json(nullptr)
                                                       : json(result.matched_name);
    game["suggested_name"] = result.suggested_name.empty()
                                 ? json(nullptr)
                                 : json(result.suggested_name);
    json roms = json::array();
    for (const auto& match : result.roms) {
      json rom = {{"name", match.expected.name},
                  {"found", match.found},
                  {"via_alt", match.via_alt},
                  {"expected_crc", match.expected.crc},
                  {"expected_md5", match.expected.md5},
                  {"expected_sha1", match.expected.sha1}};
      rom["size"] = match.expected.has_size ? json(match.expected.size)
                                            : json(nullptr);
      rom["actual_name"] = match.actual_name.empty() ? json(nullptr)
                                                     : json(match.actual_name);
      rom["actual_crc"] = match.actual_crc.empty() ? json(nullptr)
                                                   : json(match.actual_crc);
      rom["actual_md5"] = match.actual_md5.empty() ? json(nullptr)
                                                   : json(match.actual_md5);
      rom["actual_sha1"] = match.actual_sha1.empty() ? json(nullptr)
                                                     : json(match.actual_sha1);
      roms.push_back(std::move(rom));
    }
    game["roms"] = std::move(roms);
    games.push_back(std::move(game));
  }
  root["games"] = std::move(games);
  root["unknown"] = report.unknown_paths;
  json gamecube = json::array();
  for (const GameCubeInfo& info : report.gamecube) {
    json files = json::array();
    for (const GameCubeFile& file : info.files) {
      files.push_back({{"path", file.path},
                       {"offset", file.offset},
                       {"size", file.size}});
    }
    json item = {{"path", info.relative},
                 {"read_only", true},
                 {"game_code", info.header.game_code},
                 {"maker_code", info.header.maker_code},
                 {"disc_number", info.header.disc_number},
                 {"version", info.header.version},
                 {"magic", info.header.magic},
                 {"title", info.header.title},
                 {"fst_offset", info.header.fst_offset},
                 {"fst_size", info.header.fst_size},
                 {"files", std::move(files)},
                 {"blocks", {{"block_size", info.blocks.block_size},
                             {"count", info.block_summary.count},
                             {"total_size", info.block_summary.total_size},
                             {"unique_blocks", info.block_summary.unique_blocks},
                             {"unique_bytes", info.block_summary.unique_bytes},
                             {"duplicate_blocks",
                              info.block_summary.duplicate_blocks},
                             {"dedup_potential_bytes",
                              info.block_summary.dedup_potential_bytes}}}};
    item["error"] = info.error.empty() ? json(nullptr) : json(info.error);
    gamecube.push_back(std::move(item));
  }
  json chd = json::array();
  for (const ChdFileInfo& info : report.chd) {
    json item = {{"path", info.relative},
                 {"read_only", info.read_only},
                 {"status", chd_status_name(info.status)},
                 {"version", info.version},
                 {"header_length", info.header_length}};
    item["sha1"] = info.sha1.empty() ? json(nullptr) : json(info.sha1);
    item["expected_sha1"] = info.expected_sha1.empty()
                                ? json(nullptr)
                                : json(info.expected_sha1);
    item["matched_game"] = info.matched_game.empty()
                               ? json(nullptr)
                               : json(info.matched_game);
    item["matched_name"] = info.matched_name.empty()
                               ? json(nullptr)
                               : json(info.matched_name);
    item["suggested_name"] = info.suggested_name.empty()
                                 ? json(nullptr)
                                 : json(info.suggested_name);
    item["error"] = info.error.empty() ? json(nullptr) : json(info.error);
    chd.push_back(std::move(item));
  }
  root["discs"] = {{"detected", report.disc_paths.size()},
                   {"supported", false},
                   {"paths", report.disc_paths},
                   {"gamecube", std::move(gamecube)},
                   {"chd", std::move(chd)}};
  json platform_hints = json::array();
  for (const PlatformHintInfo& info : report.platform_hints) {
    platform_hints.push_back(
        {{"path", info.path},
         {"platform", platform_hint_name(info.platform)},
         {"label", platform_hint_label(info.platform)}});
  }
  root["platform_hints"] = std::move(platform_hints);
  json organize_actions = json::array();
  for (const OrganizeAction& action : report.organize.actions) {
    organize_actions.push_back(
        {{"game", action.game},
         {"source", action.source},
         {"target", action.target},
         {"op", fix_op_name(action.op)},
         {"status", organize_status_name(action.status)},
         {"bytes", action.bytes},
         {"strategy", action.strategy},
         {"error", action.error.empty() ? json(nullptr) : json(action.error)}});
  }
  root["organize"] = {{"enabled", report.organize.enabled},
                      {"root", report.organize.root},
                      {"system", report.organize.system},
                      {"planned", report.organize.planned},
                      {"already_organized", report.organize.already_organized},
                      {"conflicts", report.organize.conflicts},
                      {"missing_sources", report.organize.missing_sources},
                      {"applied", report.organize.applied},
                      {"failed", report.organize.failed},
                      {"planned_bytes", report.organize.planned_bytes},
                      {"applied_bytes", report.organize.applied_bytes},
                      {"actions", std::move(organize_actions)}};
  json plan = json::array();
  for (const auto& action : report.fix_result.actions) {
    json item = {{"op", fix_op_name(action.op)},
                 {"source", action.source},
                 {"target", action.target},
                 {"bytes", action.bytes},
                 {"replace", action.replace},
                 {"strategy", action.strategy},
                 {"applied", action.applied},
                 {"verified", action.verified},
                 {"repack_entries", action.repack_sources.size()}};
    item["error"] = action.error.empty() ? json(nullptr) : json(action.error);
    plan.push_back(std::move(item));
  }
  root["plan"] = std::move(plan);
  root["fix"] = {{"planned", report.fix_result.planned},
                 {"applied", report.fix_result.applied},
                 {"repacked", report.fix_result.repacked},
                 {"failed", report.fix_result.failed},
                 {"planned_reclaimed_bytes",
                  report.fix_result.planned_reclaimed_bytes},
                 {"reclaimed_bytes", report.fix_result.reclaimed_bytes}};
  return root.dump(2) + "\n";
}

bool rename_misnamed(AuditReport& report, bool apply, std::vector<std::string>& log,
                     std::string& error,
                     const std::vector<std::string>* only_paths) {
  bool ok = true;
  for (auto& result : report.games) {
    if (result.status != SetStatus::Misnamed) continue;
    if (only_paths != nullptr &&
        std::find(only_paths->begin(), only_paths->end(), result.matched_path) ==
            only_paths->end()) {
      continue;
    }
    if (result.suggested_name.empty() || result.matched_path.empty()) continue;
    bool disc = false;
    for (const ContentUnit& unit : report.units) {
      if (unit.path() == result.matched_path && unit.is_disc()) {
        disc = true;
        break;
      }
    }
    if (disc) {
      log.push_back("skip: disc image is read-only: " + result.matched_path);
      continue;
    }
    const fs::path source = from_utf8(result.matched_path);
    const fs::path target = source.parent_path() / from_utf8(result.suggested_name);
    if (source == target) continue;
    std::error_code ec;
    if (fs::exists(target, ec)) {
      log.push_back("skip: target already exists: " + to_utf8(target));
      continue;
    }
    if (!apply) {
      log.push_back("would rename: " + to_utf8(source) + " -> " + to_utf8(target));
      continue;
    }
    fs::rename(source, target, ec);
    if (ec) {
      error = "Cannot rename " + to_utf8(source) + ": " + ec.message();
      ok = false;
      continue;
    }
    log.push_back("renamed: " + to_utf8(source) + " -> " + to_utf8(target));
    result.matched_path = to_utf8(target);
  }
  return ok;
}

}  // namespace dater
