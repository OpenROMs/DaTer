#include <cstdlib>
#include <iostream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "auditor.h"
#include "dat_router.h"
#include "dater.h"

namespace {

struct CliOptions {
  std::string dat;
  std::string dat_dir;
  std::string folder;
  bool json = false;
  bool md5 = false;
  bool sha1 = false;
  bool rename = false;
  bool fix = false;
  bool dedup = false;
  bool hardlink = false;
  bool move = false;
  bool repack = false;
  std::string organize;
  bool recursive = true;
  bool help = false;
  bool version = false;
  unsigned threads = 0;
};

void print_usage(std::ostream& out) {
  out << "DaTer " << DATER_VERSION << " - cross-platform ROM auditor\n\n"
      << "Usage:\n"
      << "  dater --dat <file> --folder <dir> [options]\n"
      << "  dater --dat-dir <dir> --folder <dir> [options]\n\n"
      << "Options:\n"
      << "  --dat <file>       Logiqx XML or ClrMamePro DAT file\n"
      << "  --dat-dir <dir>    Folder of .dat/.xml files, one per system\n"
      << "  --folder <dir>     Folder containing ROMs and ZIP archives\n"
      << "  --json             Emit the audit report as JSON\n"
      << "  --threads <n>      Worker threads (default: CPU cores)\n"
      << "  --md5              Also compute MD5 (used when the DAT has MD5)\n"
      << "  --sha1             Also compute SHA1 (used when the DAT has SHA1)\n"
      << "  --no-recursive     Scan only the top-level folder\n"
      << "  --rename           Show renames for misnamed sets\n"
      << "  --dedup            Group identical content and show a dedup plan\n"
      << "  --hardlink         Prefer hardlinks when applying dedup fixes\n"
      << "  --move             Allow moving a source instead of copying it\n"
      << "  --repack           Rebuild fixable sets from ZIP entries (requires --fix)\n"
      << "  --organize <root>  Plan a DAT-driven layout under root (dry-run unless --fix)\n"
      << "  --fix              Apply renames, dedup/organize plans, and repack\n"
      << "  -h, --help         Show this help\n"
      << "  -V, --version      Show the version\n\n"
      << "Statuses: CORRECT, MISNAMED (checksums match, name differs),\n"
      << "          BAD (name matches, checksums differ), MISSING.\n";
}

bool parse_threads(const std::string& text, unsigned& value) {
  char* end = nullptr;
  const unsigned long parsed = std::strtoul(text.c_str(), &end, 10);
  if (text.empty() || end == nullptr || *end != '\0' || parsed > 1024) {
    return false;
  }
  value = static_cast<unsigned>(parsed);
  return true;
}

bool parse_args(int argc, char** argv, CliOptions& options, std::string& error) {
  auto need_value = [&](int& index, const std::string& name,
                        std::string& out) -> bool {
    if (index + 1 >= argc) {
      error = "Missing value for " + name;
      return false;
    }
    out = argv[++index];
    return true;
  };

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "-h" || arg == "--help") {
      options.help = true;
    } else if (arg == "-V" || arg == "--version") {
      options.version = true;
    } else if (arg == "--json") {
      options.json = true;
    } else if (arg == "--md5") {
      options.md5 = true;
    } else if (arg == "--sha1") {
      options.sha1 = true;
    } else if (arg == "--rename") {
      options.rename = true;
    } else if (arg == "--dedup") {
      options.dedup = true;
    } else if (arg == "--hardlink") {
      options.hardlink = true;
    } else if (arg == "--move") {
      options.move = true;
    } else if (arg == "--repack") {
      options.repack = true;
    } else if (arg == "--organize") {
      if (!need_value(i, arg, options.organize)) return false;
    } else if (arg.rfind("--organize=", 0) == 0) {
      options.organize = arg.substr(11);
    } else if (arg == "--fix") {
      options.fix = true;
      options.rename = true;
    } else if (arg == "--no-recursive") {
      options.recursive = false;
    } else if (arg == "--dat") {
      if (!need_value(i, arg, options.dat)) return false;
    } else if (arg.rfind("--dat=", 0) == 0) {
      options.dat = arg.substr(6);
    } else if (arg == "--dat-dir") {
      if (!need_value(i, arg, options.dat_dir)) return false;
    } else if (arg.rfind("--dat-dir=", 0) == 0) {
      options.dat_dir = arg.substr(10);
    } else if (arg == "--folder") {
      if (!need_value(i, arg, options.folder)) return false;
    } else if (arg.rfind("--folder=", 0) == 0) {
      options.folder = arg.substr(9);
    } else if (arg == "--threads") {
      std::string value;
      if (!need_value(i, arg, value)) return false;
      if (!parse_threads(value, options.threads)) {
        error = "Invalid --threads value: " + value;
        return false;
      }
    } else if (arg.rfind("--threads=", 0) == 0) {
      if (!parse_threads(arg.substr(10), options.threads)) {
        error = "Invalid --threads value: " + arg.substr(10);
        return false;
      }
    } else {
      error = "Unknown option: " + arg;
      return false;
    }
  }
  return true;
}

int run_multi(const CliOptions& cli, const dater::AuditOptions& options) {
  std::string error;
  dater::MultiAuditReport report;
  if (!dater::audit_multi(cli.dat_dir, cli.folder, options, report, error)) {
    std::cerr << "Error: " << error << "\n";
    return 1;
  }

  if (!report.reports.empty() && !report.reports.front().disc_paths.empty()) {
    std::cerr << "Note: " << report.reports.front().disc_paths.size()
              << " disc image(s) detected; disc units are read-only and "
                 "excluded from organize.\n\n";
  }

  bool renamed_any = false;
  if (cli.rename) {
    std::vector<std::string> log;
    bool rename_ok = true;
    std::string first_error;
    for (size_t i = 0; i < report.reports.size(); ++i) {
      std::string rename_error;
      if (!dater::rename_misnamed(report.reports[i], cli.fix, log,
                                  rename_error,
                                  &report.routed_paths_by_dat[i])) {
        rename_ok = false;
        if (first_error.empty()) first_error = rename_error;
      }
    }
    for (const auto& line : log) std::cerr << line << "\n";
    if (!log.empty()) std::cerr << "\n";
    if (!rename_ok) {
      std::cerr << "Error: " << first_error << "\n";
      return 1;
    }
    for (const auto& line : log) {
      if (line.rfind("renamed:", 0) == 0) renamed_any = true;
    }
  }

  if (cli.fix && renamed_any) {
    dater::MultiAuditReport refreshed;
    if (!dater::audit_multi(cli.dat_dir, cli.folder, options, refreshed,
                            error)) {
      std::cerr << "Error: " << error << "\n";
      return 1;
    }
    report = std::move(refreshed);
  }

  bool organize_ok = true;
  if (!cli.organize.empty()) {
    dater::plan_multi_organize(report, cli.organize, cli.hardlink, cli.move);
    if (cli.fix) {
      std::vector<std::string> log;
      std::string organize_error;
      organize_ok =
          dater::apply_multi_organize(report, true, log, organize_error);
      for (const auto& line : log) std::cerr << line << "\n";
      if (!organize_error.empty()) {
        std::cerr << "Error: " << organize_error << "\n";
      }
      if (!log.empty() || !organize_error.empty()) std::cerr << "\n";
    } else {
      std::cerr << "Dry run: " << report.organize.planned
                << " organize action(s), " << report.organize.planned_bytes
                << " byte(s), " << report.organize.conflicts
                << " conflict(s)\n\n";
    }
  }

  if (cli.json) {
    std::cout << dater::render_multi_json(report);
  } else {
    std::cout << dater::render_multi_text(report);
  }
  return organize_ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  CliOptions cli;
  std::string error;
  if (!parse_args(argc, argv, cli, error)) {
    std::cerr << "Error: " << error << "\n\n";
    print_usage(std::cerr);
    return 2;
  }
  if (cli.help) {
    print_usage(std::cout);
    return 0;
  }
  if (cli.version) {
    std::cout << "DaTer " << DATER_VERSION << "\n";
    return 0;
  }
  if (!cli.dat.empty() && !cli.dat_dir.empty()) {
    std::cerr << "Error: --dat and --dat-dir are mutually exclusive\n\n";
    print_usage(std::cerr);
    return 2;
  }
  if (cli.dat.empty() && cli.dat_dir.empty()) {
    std::cerr << "Error: --dat or --dat-dir is required\n\n";
    print_usage(std::cerr);
    return 2;
  }
  if (cli.folder.empty()) {
    std::cerr << "Error: --folder is required\n\n";
    print_usage(std::cerr);
    return 2;
  }
  if (cli.repack && !cli.fix) {
    std::cerr << "Error: --repack requires --fix\n\n";
    print_usage(std::cerr);
    return 2;
  }
  if (cli.repack) cli.dedup = true;

  dater::AuditOptions options;
  options.hash_md5 = cli.md5;
  options.hash_sha1 = cli.sha1;
  options.dedup = cli.dedup;
  options.hardlink = cli.hardlink;
  options.move = cli.move;
  options.repack = cli.repack;
  options.recursive = cli.recursive;
  options.threads = cli.threads;

  if (!cli.dat_dir.empty()) {
    if (cli.dedup || cli.repack) {
      std::cerr << "Error: --dedup and --repack are not supported with "
                   "--dat-dir yet\n\n";
      print_usage(std::cerr);
      return 2;
    }
    return run_multi(cli, options);
  }

  dater::AuditReport report;
  if (!dater::audit(cli.dat, cli.folder, options, report, error)) {
    std::cerr << "Error: " << error << "\n";
    return 1;
  }

  if (!report.disc_paths.empty()) {
    std::unordered_map<std::string, const dater::GameCubeInfo*> gamecube;
    for (const auto& info : report.gamecube) gamecube[info.relative] = &info;
    std::unordered_map<std::string, const dater::ChdFileInfo*> chd;
    for (const auto& info : report.chd) chd[info.relative] = &info;
    const size_t covered = report.gamecube.size() + report.chd.size();
    const size_t unsupported =
        covered < report.disc_paths.size() ? report.disc_paths.size() - covered
                                           : 0;
    std::cerr << "Note: " << report.disc_paths.size()
              << " disc image(s) detected";
    if (unsupported > 0) {
      std::cerr << ", " << unsupported << " not yet supported";
    }
    std::cerr << ":\n";
    for (const auto& path : report.disc_paths) {
      const auto gc = gamecube.find(path);
      if (gc != gamecube.end()) {
        std::cerr << "  " << path << " (GameCube, read-only)\n";
        continue;
      }
      const auto chd_file = chd.find(path);
      if (chd_file != chd.end()) {
        std::cerr << "  " << path << " (CHD";
        if (chd_file->second->version != 0) {
          std::cerr << " v" << chd_file->second->version;
        }
        std::cerr << ", read-only, "
                  << dater::chd_status_name(chd_file->second->status) << ")\n";
        continue;
      }
      std::cerr << "  " << path << " (not yet supported)\n";
    }
    std::cerr << "\n";
  }

  bool renamed_any = false;
  if (cli.rename) {
    std::vector<std::string> log;
    std::string rename_error;
    if (!dater::rename_misnamed(report, cli.fix, log, rename_error)) {
      for (const auto& line : log) std::cerr << line << "\n";
      std::cerr << "Error: " << rename_error << "\n";
      return 1;
    }
    for (const auto& line : log) std::cerr << line << "\n";
    if (!log.empty()) std::cerr << "\n";
    for (const auto& line : log) {
      if (line.rfind("renamed:", 0) == 0) renamed_any = true;
    }
  }

  bool fix_ok = true;
  if (cli.dedup) {
    if (cli.fix && renamed_any) {
      dater::AuditReport refreshed;
      if (!dater::audit(cli.dat, cli.folder, options, refreshed, error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
      }
      report = std::move(refreshed);
    }
    dater::FixResult plan =
        dater::plan_fixes(report, cli.hardlink, cli.move, cli.repack);
    if (cli.fix) {
      std::vector<std::string> log;
      std::string fix_error;
      fix_ok = dater::apply_fixes(plan, true, log, fix_error);
      for (const auto& line : log) std::cerr << line << "\n";
      if (!fix_error.empty()) std::cerr << "Error: " << fix_error << "\n";
      if (!log.empty()) std::cerr << "\n";
      report.fix_result = plan;
    } else {
      std::cerr << "Dry run: " << plan.planned << " dedup action(s), "
                << plan.planned_reclaimed_bytes << " bytes reclaimable\n\n";
    }
  }

  bool organize_ok = true;
  if (!cli.organize.empty()) {
    dater::AuditReport organize_base;
    const dater::AuditReport* base = &report;
    if (cli.fix) {
      if (!dater::audit(cli.dat, cli.folder, options, organize_base, error)) {
        std::cerr << "Error: " << error << "\n";
        return 1;
      }
      base = &organize_base;
    }
    dater::OrganizePlan plan = dater::plan_organize(
        *base, cli.organize, cli.hardlink, cli.move);
    if (cli.fix) {
      std::vector<std::string> log;
      std::string organize_error;
      organize_ok = dater::apply_organize(plan, true, log, organize_error);
      for (const auto& line : log) std::cerr << line << "\n";
      if (!organize_error.empty()) {
        std::cerr << "Error: " << organize_error << "\n";
      }
      if (!log.empty() || !organize_error.empty()) std::cerr << "\n";
    } else {
      std::cerr << "Dry run: " << plan.planned << " organize action(s), "
                << plan.planned_bytes << " byte(s), " << plan.conflicts
                << " conflict(s)\n\n";
    }
    report.organize = std::move(plan);
  }

  if (cli.json) {
    std::cout << dater::render_json(report);
  } else {
    std::cout << dater::render_text(report);
  }
  return (fix_ok && organize_ok) ? 0 : 1;
}
