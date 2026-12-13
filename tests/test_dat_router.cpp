#include <filesystem>
#include <string>
#include <vector>

#include "auditor.h"
#include "catch.hpp"
#include "dat_router.h"
#include "hash.h"
#include "nlohmann/json.hpp"
#include "test_util.h"

namespace {

namespace fs = std::filesystem;

std::string crc_hex(const std::string& text) {
  dater::FileHashes hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                    false, false, hashes);
  return dater::crc32_hex(hashes.crc);
}

struct TestGame {
  std::string name;
  std::string rom;
  std::string content;
};

std::string xml_dat(const std::string& name,
                    const std::vector<TestGame>& games) {
  std::string dat = "<?xml version=\"1.0\"?>\n<datafile>\n  <header><name>" +
                    name + "</name></header>\n";
  for (const TestGame& game : games) {
    dat += "  <game name=\"" + game.name + "\">\n    <description>" +
           game.name + "</description>\n    <rom name=\"" + game.rom +
           "\" size=\"" + std::to_string(game.content.size()) + "\" crc=\"" +
           crc_hex(game.content) + "\"/>\n  </game>\n";
  }
  dat += "</datafile>\n";
  return dat;
}

std::string cmp_dat(const std::string& name,
                    const std::vector<TestGame>& games) {
  std::string dat = "clrmamepro (\n    name \"" + name + "\"\n    description \"" +
                    name + "\"\n    version 1.0\n)\n\n";
  for (const TestGame& game : games) {
    dat += "game (\n    name \"" + game.name + "\"\n    description \"" +
           game.name + "\"\n    rom ( name \"" + game.rom + "\" size " +
           std::to_string(game.content.size()) + " crc " + crc_hex(game.content) +
           " )\n)\n\n";
  }
  return dat;
}

void write_file(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  test_util::write_text(path, text);
}

dater::AuditOptions one_thread() {
  dater::AuditOptions options;
  options.threads = 1;
  return options;
}

size_t dat_index(const dater::MultiAuditReport& report, const std::string& name) {
  for (size_t i = 0; i < report.reports.size(); ++i) {
    if (report.reports[i].dat.name == name) return i;
  }
  return report.reports.size();
}

const dater::OrganizeAction* find_action(const dater::OrganizePlan& plan,
                                         const std::string& game) {
  for (const auto& action : plan.actions) {
    if (action.game == game) return &action;
  }
  return nullptr;
}

std::string saturn_blob() {
  std::string data(4096, '\0');
  data.replace(0x10, 15, "SEGA SEGASATURN");
  return data;
}

}  // namespace

TEST_CASE("multi-DAT routes disjoint checksums to their own DATs") {
  test_util::TempDir dir("router_disjoint");
  const fs::path dats = dir.path() / "dats";
  const fs::path roms = dir.path() / "roms";
  const fs::path out = dir.path() / "out";
  write_file(dats / "system_a.xml",
             xml_dat("System A", {{"Alpha", "Alpha.bin", "alpha-content"}}));
  write_file(dats / "system_b.dat",
             cmp_dat("System B", {{"Beta", "Beta.bin", "beta-content"}}));
  write_file(roms / "Alpha.bin", "alpha-content");
  write_file(roms / "Beta.bin", "beta-content");

  dater::MultiAuditReport report;
  std::string error;
  REQUIRE(dater::audit_multi(dats.string(), roms.string(), one_thread(), report,
                             error));
  REQUIRE(error.empty());
  REQUIRE(report.reports.size() == 2);
  REQUIRE(report.routing.routed == 2);
  REQUIRE(report.routing.ambiguous.empty());
  REQUIRE(report.routing.unmatched.empty());
  REQUIRE(report.routing.dats.size() == 2);

  const size_t a = dat_index(report, "System A");
  const size_t b = dat_index(report, "System B");
  REQUIRE(a < report.reports.size());
  REQUIRE(b < report.reports.size());
  REQUIRE(report.routing.dats[a].matched == 1);
  REQUIRE(report.routing.dats[b].matched == 1);
  REQUIRE(report.routed_paths_by_dat[a].size() == 1);
  REQUIRE(report.routed_paths_by_dat[b].size() == 1);

  dater::plan_multi_organize(report, out.string(), false, false);
  REQUIRE(report.organize.planned == 2);
  const auto* alpha = find_action(report.organize, "Alpha");
  const auto* beta = find_action(report.organize, "Beta");
  REQUIRE(alpha != nullptr);
  REQUIRE(beta != nullptr);
  REQUIRE(alpha->target == (out / "System A" / "Alpha.bin").string());
  REQUIRE(beta->target == (out / "System B" / "Beta.bin").string());

  std::vector<std::string> log;
  REQUIRE(dater::apply_multi_organize(report, true, log, error));
  REQUIRE(fs::exists(out / "System A" / "Alpha.bin"));
  REQUIRE(fs::exists(out / "System B" / "Beta.bin"));
}

TEST_CASE("multi-DAT uses a platform hint to disambiguate duplicate checksums") {
  test_util::TempDir dir("router_hint");
  const fs::path dats = dir.path() / "dats";
  const fs::path roms = dir.path() / "roms";
  const fs::path out = dir.path() / "out";
  const std::string blob = saturn_blob();
  write_file(dats / "saturn.xml",
             xml_dat("Sega - Saturn",
                     {{"Saturn Shared", "Saturn Shared.bin", blob}}));
  write_file(dats / "segacd.dat",
             cmp_dat("Sega - Sega CD",
                     {{"Sega CD Shared", "Sega CD Shared.bin", blob}}));
  write_file(roms / "shared.bin", blob);

  dater::MultiAuditReport report;
  std::string error;
  REQUIRE(dater::audit_multi(dats.string(), roms.string(), one_thread(), report,
                             error));
  REQUIRE(report.routing.ambiguous.empty());
  REQUIRE(report.routing.hint_resolved.size() == 1);
  REQUIRE(report.routing.hint_resolved[0].dat == "Sega - Saturn");
  REQUIRE(report.routing.hint_resolved[0].platform_hint == "saturn");
  const size_t saturn = dat_index(report, "Sega - Saturn");
  const size_t segacd = dat_index(report, "Sega - Sega CD");
  REQUIRE(report.routed_paths_by_dat[saturn].size() == 1);
  REQUIRE(report.routed_paths_by_dat[segacd].empty());

  dater::plan_multi_organize(report, out.string(), false, false);
  REQUIRE(report.organize.planned == 1);
  const auto* action = find_action(report.organize, "Saturn Shared");
  REQUIRE(action != nullptr);
  REQUIRE(action->target ==
          (out / "Sega - Saturn" / "Saturn Shared.bin").string());
}

TEST_CASE("multi-DAT reports duplicate checksums without a hint as ambiguous") {
  test_util::TempDir dir("router_ambiguous");
  const fs::path dats = dir.path() / "dats";
  const fs::path roms = dir.path() / "roms";
  const fs::path out = dir.path() / "out";
  write_file(dats / "a.xml",
             xml_dat("System A", {{"Shared A", "Shared A.bin", "plain-dup"}}));
  write_file(dats / "b.dat",
             cmp_dat("System B", {{"Shared B", "Shared B.bin", "plain-dup"}}));
  write_file(roms / "shared.bin", "plain-dup");

  dater::MultiAuditReport report;
  std::string error;
  REQUIRE(dater::audit_multi(dats.string(), roms.string(), one_thread(), report,
                             error));
  REQUIRE(report.routing.routed == 0);
  REQUIRE(report.routing.ambiguous.size() == 1);
  REQUIRE(report.routing.ambiguous[0].path == "shared.bin");
  REQUIRE(report.routing.ambiguous[0].candidates.size() == 2);
  REQUIRE(report.routing.ambiguous[0].platform_hint.empty());
  for (const auto& paths : report.routed_paths_by_dat) {
    REQUIRE(paths.empty());
  }

  dater::plan_multi_organize(report, out.string(), false, false);
  REQUIRE(report.organize.planned == 0);
  REQUIRE(report.organize.actions.empty());
}

TEST_CASE("multi-DAT reports a file matching no DAT as unmatched") {
  test_util::TempDir dir("router_unmatched");
  const fs::path dats = dir.path() / "dats";
  const fs::path roms = dir.path() / "roms";
  write_file(dats / "a.xml",
             xml_dat("System A", {{"Alpha", "Alpha.bin", "alpha"}}));
  write_file(roms / "unknown.bin", "unknown");

  dater::MultiAuditReport report;
  std::string error;
  REQUIRE(dater::audit_multi(dats.string(), roms.string(), one_thread(), report,
                             error));
  REQUIRE(report.routing.routed == 0);
  REQUIRE(report.routing.ambiguous.empty());
  REQUIRE(report.routing.unmatched.size() == 1);
  REQUIRE(report.routing.unmatched[0] == "unknown.bin");
  REQUIRE(report.reports[0].missing == 1);
}

TEST_CASE("single-DAT JSON stays free of routing fields") {
  dater::AuditOptions options;
  options.threads = 1;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(test_util::fixture_dir() + "/sample.dat",
                       test_util::fixture_dir() + "/roms", options, report,
                       error));
  const auto json = nlohmann::json::parse(dater::render_json(report));
  REQUIRE(json.find("routing") == json.end());
  REQUIRE(json.find("dats") == json.end());
  REQUIRE(json.find("dat") != json.end());
}

TEST_CASE("multi-DAT JSON contains routing and per-DAT sections") {
  test_util::TempDir dir("router_json");
  const fs::path dats = dir.path() / "dats";
  const fs::path roms = dir.path() / "roms";
  write_file(dats / "a.xml",
             xml_dat("System A", {{"Alpha", "Alpha.bin", "alpha"}}));
  write_file(dats / "b.dat",
             cmp_dat("System B", {{"Beta", "Beta.bin", "beta"}}));
  write_file(roms / "Alpha.bin", "alpha");
  write_file(roms / "Beta.bin", "beta");

  dater::MultiAuditReport report;
  std::string error;
  REQUIRE(dater::audit_multi(dats.string(), roms.string(), one_thread(), report,
                             error));
  const auto json = nlohmann::json::parse(dater::render_multi_json(report));
  REQUIRE(json["routing"]["routed"] == 2);
  REQUIRE(json["routing"]["dats"].size() == 2);
  REQUIRE(json["dats"].size() == 2);
  REQUIRE(json["dats"][0]["dat"]["name"] == "System A");
  REQUIRE(json["dats"][1]["dat"]["name"] == "System B");
}
