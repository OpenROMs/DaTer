#include "dat_router.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iomanip>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "common.h"
#include "dater.h"
#include "disc/platform_sniff.h"
#include "nlohmann/json.hpp"

namespace dater {
namespace {

namespace fs = std::filesystem;

std::string normalize_words(const std::string& value) {
  std::string out;
  bool pending_space = false;
  for (unsigned char c : value) {
    if (std::isalnum(c)) {
      if (pending_space && !out.empty()) out.push_back(' ');
      out.push_back(static_cast<char>(std::tolower(c)));
      pending_space = false;
    } else {
      pending_space = true;
    }
  }
  return out;
}

bool dat_matches_hint(const Dat& dat, PlatformHint hint) {
  const std::string text =
      normalize_words(dat.name + " " + dat.description + " " + dat.path);
  switch (hint) {
    case PlatformHint::Saturn:
      return text.find("saturn") != std::string::npos;
    case PlatformHint::SegaCd:
      return text.find("sega cd") != std::string::npos ||
             text.find("mega cd") != std::string::npos;
    case PlatformHint::PcEngineCd:
      return text.find("pc engine cd") != std::string::npos ||
             text.find("pce cd") != std::string::npos ||
             text.find("turbografx cd") != std::string::npos ||
             text.find("turbo grafx cd") != std::string::npos;
    case PlatformHint::NeogeoCd:
      return text.find("neo geo cd") != std::string::npos;
  }
  return false;
}

const PlatformHintInfo* hint_for_unit(
    const ContentUnit& unit, const std::vector<PlatformHintInfo>& hints) {
  const std::string relative = unit.relative();
  for (const PlatformHintInfo& info : hints) {
    if (info.path == relative) return &info;
  }
  if (!unit.is_dir_group()) return nullptr;
  const std::string prefix = relative + "/";
  for (const PlatformHintInfo& info : hints) {
    if (info.path.size() > prefix.size() &&
        info.path.compare(0, prefix.size(), prefix) == 0) {
      return &info;
    }
  }
  return nullptr;
}

std::vector<std::string> dat_paths_in(const std::string& dat_dir,
                                      std::string& error) {
  const fs::path root = from_utf8(dat_dir);
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    error = "DAT folder not found: " + dat_dir;
    return {};
  }
  std::vector<std::string> paths;
  for (fs::recursive_directory_iterator it(
           root, fs::directory_options::skip_permission_denied, ec),
       end;
       it != end; it.increment(ec)) {
    if (ec) {
      ec.clear();
      continue;
    }
    if (!it->is_regular_file(ec)) continue;
    const std::string ext = extension_lower(it->path());
    if (ext == ".dat" || ext == ".xml") paths.push_back(to_utf8(it->path()));
  }
  std::sort(paths.begin(), paths.end());
  return paths;
}

void recount_plan(OrganizePlan& plan) {
  plan.planned = 0;
  plan.already_organized = 0;
  plan.conflicts = 0;
  plan.missing_sources = 0;
  plan.applied = 0;
  plan.failed = 0;
  plan.planned_bytes = 0;
  plan.applied_bytes = 0;
  for (const OrganizeAction& action : plan.actions) {
    switch (action.status) {
      case OrganizeStatus::Planned:
        ++plan.planned;
        plan.planned_bytes += action.bytes;
        break;
      case OrganizeStatus::AlreadyOrganized: ++plan.already_organized; break;
      case OrganizeStatus::Conflict: ++plan.conflicts; break;
      case OrganizeStatus::MissingSource: ++plan.missing_sources; break;
      case OrganizeStatus::Applied:
        ++plan.applied;
        plan.applied_bytes += action.bytes;
        break;
      case OrganizeStatus::Failed: ++plan.failed; break;
    }
  }
}

void merge_plans(MultiAuditReport& report) {
  OrganizePlan combined;
  combined.enabled = true;
  combined.root = report.organize.root;
  combined.system = "multiple DATs";
  for (const AuditReport& dat_report : report.reports) {
    for (const OrganizeAction& action : dat_report.organize.actions) {
      combined.actions.push_back(action);
    }
  }
  recount_plan(combined);
  report.organize = std::move(combined);
}

void mark_cross_dat_conflicts(MultiAuditReport& report) {
  std::unordered_map<std::string, std::vector<std::pair<size_t, size_t>>>
      by_target;
  for (size_t dat = 0; dat < report.reports.size(); ++dat) {
    const auto& actions = report.reports[dat].organize.actions;
    for (size_t i = 0; i < actions.size(); ++i) {
      if (actions[i].target.empty()) continue;
      by_target[actions[i].target].push_back({dat, i});
    }
  }
  for (auto& item : by_target) {
    if (item.second.size() < 2) continue;
    for (const auto& ref : item.second) {
      OrganizeAction& action =
          report.reports[ref.first].organize.actions[ref.second];
      if (action.status == OrganizeStatus::Conflict) continue;
      action.status = OrganizeStatus::Conflict;
      action.error = "destination already planned by another DAT";
    }
  }
  for (AuditReport& dat_report : report.reports) {
    recount_plan(dat_report.organize);
  }
}

}  // namespace

bool audit_multi(const std::string& dat_dir, const std::string& folder,
                 const AuditOptions& options, MultiAuditReport& report,
                 std::string& error) {
  error.clear();
  report = MultiAuditReport{};
  report.dat_dir = dat_dir;
  report.folder = folder;
  report.options = options;

  const std::vector<std::string> dat_paths = dat_paths_in(dat_dir, error);
  if (!error.empty()) return false;
  if (dat_paths.empty()) {
    error = "No .dat or .xml DAT files found in: " + dat_dir;
    return false;
  }

  std::vector<Dat> dats;
  dats.reserve(dat_paths.size());
  for (const std::string& path : dat_paths) {
    Dat dat;
    std::string parse_error;
    if (!parse_dat_file(path, dat, parse_error)) {
      error = "Cannot parse DAT " + path + ": " + parse_error;
      return false;
    }
    dats.push_back(std::move(dat));
  }

  std::vector<ContentUnit> units;
  std::vector<std::string> disc_paths;
  unsigned threads_used = 1;
  if (!scan_units(folder, options, units, disc_paths, threads_used, error)) {
    return false;
  }
  report.threads_used = threads_used;

  report.reports.reserve(dats.size());
  for (const Dat& dat : dats) {
    AuditReport dat_report;
    if (!audit_scanned(dat, folder, options, units, disc_paths, threads_used,
                       dat_report, error)) {
      return false;
    }
    report.reports.push_back(std::move(dat_report));
  }

  std::unordered_map<std::string, size_t> unit_by_path;
  for (size_t i = 0; i < units.size(); ++i) unit_by_path[units[i].path()] = i;

  std::vector<std::set<size_t>> candidates(units.size());
  for (size_t dat = 0; dat < report.reports.size(); ++dat) {
    for (const GameResult& game : report.reports[dat].games) {
      if (game.status != SetStatus::Correct &&
          game.status != SetStatus::Misnamed) {
        continue;
      }
      const auto found = unit_by_path.find(game.matched_path);
      if (found == unit_by_path.end()) continue;
      candidates[found->second].insert(dat);
    }
  }

  const std::vector<PlatformHintInfo>* hints = nullptr;
  if (!report.reports.empty()) hints = &report.reports.front().platform_hints;
  report.routed_paths_by_dat.resize(report.reports.size());
  report.routing.dats.resize(report.reports.size());
  for (size_t dat = 0; dat < report.reports.size(); ++dat) {
    DatRouteSummary& summary = report.routing.dats[dat];
    summary.path = report.reports[dat].dat.path;
    summary.name = report.reports[dat].dat.name;
    summary.matched = report.reports[dat].correct;
    summary.misnamed = report.reports[dat].misnamed;
    summary.bad = report.reports[dat].bad;
    summary.missing = report.reports[dat].missing;
  }

  auto route_to = [&](size_t unit_index, size_t dat) {
    report.routed_paths_by_dat[dat].push_back(units[unit_index].path());
    ++report.routing.dats[dat].routed;
    ++report.routing.routed;
  };

  for (size_t i = 0; i < units.size(); ++i) {
    const std::set<size_t>& candidates_for_unit = candidates[i];
    if (candidates_for_unit.empty()) {
      report.routing.unmatched.push_back(units[i].relative());
      continue;
    }
    if (candidates_for_unit.size() == 1) {
      route_to(i, *candidates_for_unit.begin());
      continue;
    }
    const PlatformHintInfo* hint =
        hints == nullptr ? nullptr : hint_for_unit(units[i], *hints);
    if (hint != nullptr) {
      std::vector<size_t> narrowed;
      for (size_t dat : candidates_for_unit) {
        if (dat_matches_hint(report.reports[dat].dat, hint->platform)) {
          narrowed.push_back(dat);
        }
      }
      if (narrowed.size() == 1) {
        route_to(i, narrowed.front());
        report.routing.hint_resolved.push_back(
            {units[i].relative(), report.reports[narrowed.front()].dat.name,
             platform_hint_name(hint->platform)});
        continue;
      }
    }
    AmbiguousRoute ambiguous;
    ambiguous.path = units[i].relative();
    if (hint != nullptr) {
      ambiguous.platform_hint = platform_hint_name(hint->platform);
    }
    for (size_t dat : candidates_for_unit) {
      ambiguous.candidates.push_back(report.reports[dat].dat.name);
    }
    report.routing.ambiguous.push_back(std::move(ambiguous));
  }

  for (auto& paths : report.routed_paths_by_dat) {
    std::sort(paths.begin(), paths.end());
  }
  std::sort(report.routing.unmatched.begin(), report.routing.unmatched.end());
  std::sort(report.routing.ambiguous.begin(), report.routing.ambiguous.end(),
            [](const AmbiguousRoute& a, const AmbiguousRoute& b) {
              return a.path < b.path;
            });
  std::sort(report.routing.hint_resolved.begin(),
            report.routing.hint_resolved.end(),
            [](const HintResolvedRoute& a, const HintResolvedRoute& b) {
              return a.path < b.path;
            });
  return true;
}

void plan_multi_organize(MultiAuditReport& report, const std::string& root,
                         bool prefer_hardlink, bool allow_move) {
  report.organize = OrganizePlan{};
  report.organize.enabled = true;
  report.organize.root = root;
  for (size_t dat = 0; dat < report.reports.size(); ++dat) {
    report.reports[dat].organize =
        plan_organize(report.reports[dat], root, prefer_hardlink, allow_move,
                      &report.routed_paths_by_dat[dat]);
  }
  mark_cross_dat_conflicts(report);
  merge_plans(report);
}

bool apply_multi_organize(MultiAuditReport& report, bool apply,
                          std::vector<std::string>& log, std::string& error) {
  error.clear();
  bool ok = true;
  for (AuditReport& dat_report : report.reports) {
    if (!dat_report.organize.enabled) continue;
    std::string dat_error;
    if (!apply_organize(dat_report.organize, apply, log, dat_error)) {
      ok = false;
      if (error.empty()) error = dat_error;
    }
  }
  merge_plans(report);
  return ok;
}

std::string render_multi_text(const MultiAuditReport& report) {
  std::ostringstream out;
  out << "DaTer " << DATER_VERSION << " - multi-DAT audit\n";
  out << "DAT dir: " << report.dat_dir << "\n";
  out << "Folder:  " << report.folder << "\n";
  out << "Threads: " << report.threads_used << "  DATs: "
      << report.reports.size() << "\n\n";

  out << std::left << std::setw(28) << "DAT" << std::setw(9) << "MATCHED"
      << std::setw(9) << "MISNAMED" << std::setw(6) << "BAD"
      << std::setw(8) << "MISSING" << "ROUTED\n";
  out << std::string(68, '-') << "\n";
  for (const DatRouteSummary& dat : report.routing.dats) {
    std::string name = dat.name;
    if (name.size() > 26) name = name.substr(0, 25) + "~";
    out << std::left << std::setw(28) << name << std::setw(9) << dat.matched
        << std::setw(9) << dat.misnamed << std::setw(6) << dat.bad
        << std::setw(8) << dat.missing << dat.routed << "\n";
  }
  out << "\nRouting: " << report.routing.routed << " routed, "
      << report.routing.ambiguous.size() << " ambiguous, "
      << report.routing.unmatched.size() << " unmatched\n";
  for (const HintResolvedRoute& route : report.routing.hint_resolved) {
    out << "  hint: " << route.path << " -> " << route.dat << " ("
        << route.platform_hint << ")\n";
  }
  for (const AmbiguousRoute& route : report.routing.ambiguous) {
    out << "  ambiguous: " << route.path << " (";
    for (size_t i = 0; i < route.candidates.size(); ++i) {
      if (i != 0) out << ", ";
      out << route.candidates[i];
    }
    out << ")";
    if (!route.platform_hint.empty()) out << " hint=" << route.platform_hint;
    out << "\n";
  }
  for (const std::string& path : report.routing.unmatched) {
    out << "  unmatched: " << path << "\n";
  }
  if (report.organize.enabled) {
    out << "\nOrganize plan: " << report.organize.planned << " planned, "
        << report.organize.already_organized << " already organized, "
        << report.organize.conflicts << " conflict(s), "
        << report.organize.planned_bytes << " byte(s)\n";
    for (const OrganizeAction& action : report.organize.actions) {
      out << "  [" << organize_status_name(action.status) << "] "
          << action.game << ": " << action.source << " -> " << action.target;
      if (!action.error.empty()) out << " (" << action.error << ")";
      out << "\n";
    }
  }
  return out.str();
}

std::string render_multi_json(const MultiAuditReport& report) {
  using nlohmann::json;
  json root;
  root["tool"] = "dater";
  root["version"] = DATER_VERSION;
  root["mode"] = "multi_dat";
  root["dat_dir"] = report.dat_dir;
  root["folder"] = report.folder;
  root["options"] = {{"md5", report.options.hash_md5},
                     {"sha1", report.options.hash_sha1},
                     {"dedup", report.options.dedup},
                     {"hardlink", report.options.hardlink},
                     {"move", report.options.move},
                     {"repack", report.options.repack},
                     {"threads", report.options.threads}};

  json dats = json::array();
  for (const DatRouteSummary& dat : report.routing.dats) {
    dats.push_back({{"path", dat.path},
                    {"name", dat.name},
                    {"matched", dat.matched},
                    {"misnamed", dat.misnamed},
                    {"bad", dat.bad},
                    {"missing", dat.missing},
                    {"routed", dat.routed}});
  }
  json ambiguous = json::array();
  for (const AmbiguousRoute& route : report.routing.ambiguous) {
    ambiguous.push_back(
        {{"path", route.path},
         {"candidates", route.candidates},
         {"platform_hint", route.platform_hint.empty()
                               ? json(nullptr)
                               : json(route.platform_hint)}});
  }
  json hint_resolved = json::array();
  for (const HintResolvedRoute& route : report.routing.hint_resolved) {
    hint_resolved.push_back({{"path", route.path},
                             {"dat", route.dat},
                             {"platform_hint", route.platform_hint}});
  }
  root["routing"] = {{"dats", std::move(dats)},
                     {"routed", report.routing.routed},
                     {"ambiguous", std::move(ambiguous)},
                     {"hint_resolved", std::move(hint_resolved)},
                     {"unmatched", report.routing.unmatched}};

  json sections = json::array();
  for (const AuditReport& dat_report : report.reports) {
    sections.push_back(json::parse(render_json(dat_report)));
  }
  root["dats"] = std::move(sections);
  return root.dump(2) + "\n";
}

}  // namespace dater
