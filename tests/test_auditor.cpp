#include <filesystem>
#include <string>
#include <vector>

#include "auditor.h"
#include "catch.hpp"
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

const dater::GameResult* find_result(const dater::AuditReport& report,
                                     const std::string& name) {
  for (const auto& result : report.games) {
    if (result.game.name == name) return &result;
  }
  return nullptr;
}

dater::AuditReport audit_fixtures(const std::string& folder,
                                  const dater::AuditOptions& options = {}) {
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(test_util::fixture_dir() + "/sample.dat", folder, options,
                       report, error));
  REQUIRE(error.empty());
  return report;
}

}  // namespace

TEST_CASE("audit classifies the fixture DAT against the fixture folder") {
  const dater::AuditReport report =
      audit_fixtures(test_util::fixture_dir() + "/roms");
  REQUIRE(report.total() == 5);
  REQUIRE(report.correct == 2);
  REQUIRE(report.misnamed == 1);
  REQUIRE(report.bad == 1);
  REQUIRE(report.missing == 1);
  REQUIRE(report.unknown_paths.empty());

  const auto* game_a = find_result(report, "Game A");
  REQUIRE(game_a != nullptr);
  REQUIRE(game_a->status == dater::SetStatus::Correct);

  const auto* game_b = find_result(report, "Game B");
  REQUIRE(game_b != nullptr);
  REQUIRE(game_b->status == dater::SetStatus::Misnamed);
  REQUIRE(game_b->suggested_name == "Game B.bin");

  const auto* game_c = find_result(report, "Game C");
  REQUIRE(game_c != nullptr);
  REQUIRE(game_c->status == dater::SetStatus::Correct);
  REQUIRE(game_c->roms.size() == 2);
  REQUIRE(game_c->roms[0].found);
  REQUIRE(game_c->roms[1].found);

  const auto* game_d = find_result(report, "Game D");
  REQUIRE(game_d != nullptr);
  REQUIRE(game_d->status == dater::SetStatus::Bad);
  REQUIRE(game_d->detail.find("b631115b") != std::string::npos);
  REQUIRE(game_d->detail.find("16d207c6") != std::string::npos);

  const auto* game_e = find_result(report, "Game E");
  REQUIRE(game_e != nullptr);
  REQUIRE(game_e->status == dater::SetStatus::Missing);
}

TEST_CASE("audit supports MD5 and SHA1 matching") {
  dater::AuditOptions options;
  options.hash_md5 = true;
  options.hash_sha1 = true;
  const dater::AuditReport report =
      audit_fixtures(test_util::fixture_dir() + "/roms", options);
  REQUIRE(report.correct == 2);
  REQUIRE(report.misnamed == 1);
  REQUIRE(report.bad == 1);
  REQUIRE(report.missing == 1);
  const auto* game_c = find_result(report, "Game C");
  REQUIRE(game_c != nullptr);
  REQUIRE(game_c->status == dater::SetStatus::Correct);
  REQUIRE(game_c->roms[0].actual_sha1 ==
          "61488ef30e54536bb4b79e2e51333a1eacacd81d");
}

TEST_CASE("audit is deterministic across thread counts") {
  dater::AuditOptions single;
  single.threads = 1;
  dater::AuditOptions many;
  many.threads = 4;
  const auto one = audit_fixtures(test_util::fixture_dir() + "/roms", single);
  const auto four = audit_fixtures(test_util::fixture_dir() + "/roms", many);
  REQUIRE(one.correct == four.correct);
  REQUIRE(one.misnamed == four.misnamed);
  REQUIRE(one.bad == four.bad);
  REQUIRE(one.missing == four.missing);
  for (size_t i = 0; i < one.games.size(); ++i) {
    REQUIRE(one.games[i].status == four.games[i].status);
  }
}

TEST_CASE("JSON report is valid and carries the expected fields") {
  const dater::AuditReport report =
      audit_fixtures(test_util::fixture_dir() + "/roms");
  const auto json = nlohmann::json::parse(dater::render_json(report));
  REQUIRE(json["tool"] == "dater");
  REQUIRE(json["dat"]["name"] == "Sample DAT");
  REQUIRE(json["stats"]["total"] == 5);
  REQUIRE(json["stats"]["correct"] == 2);
  REQUIRE(json["stats"]["misnamed"] == 1);
  REQUIRE(json["stats"]["bad"] == 1);
  REQUIRE(json["stats"]["missing"] == 1);
  REQUIRE(json["games"].size() == 5);
  bool found_misnamed = false;
  for (const auto& game : json["games"]) {
    if (game["name"] == "Game B") {
      REQUIRE(game["status"] == "misnamed");
      REQUIRE(game["suggested_name"] == "Game B.bin");
      found_misnamed = true;
    }
  }
  REQUIRE(found_misnamed);
}

TEST_CASE("text report contains the status table") {
  const dater::AuditReport report =
      audit_fixtures(test_util::fixture_dir() + "/roms");
  const std::string text = dater::render_text(report);
  REQUIRE(text.find("CORRECT") != std::string::npos);
  REQUIRE(text.find("MISNAMED") != std::string::npos);
  REQUIRE(text.find("BAD") != std::string::npos);
  REQUIRE(text.find("MISSING") != std::string::npos);
  REQUIRE(text.find("Summary: 5 sets") != std::string::npos);
}

TEST_CASE("rename_misnamed plans and applies renames") {
  test_util::TempDir dir("rename");
  fs::copy(fs::path(test_util::fixture_dir()) / "roms", dir.path() / "roms",
           fs::copy_options::recursive);
  const auto dat_path = dir.path() / "sample.dat";
  fs::copy_file(fs::path(test_util::fixture_dir()) / "sample.dat", dat_path);

  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), (dir.path() / "roms").string(), {},
                       report, error));
  REQUIRE(report.misnamed == 1);

  std::vector<std::string> log;
  REQUIRE(dater::rename_misnamed(report, false, log, error));
  REQUIRE(log.size() == 1);
  REQUIRE(log[0].find("would rename") != std::string::npos);
  REQUIRE(fs::exists(dir.path() / "roms" / "Misnamed Set.bin"));
  REQUIRE_FALSE(fs::exists(dir.path() / "roms" / "Game B.bin"));

  log.clear();
  REQUIRE(dater::rename_misnamed(report, true, log, error));
  REQUIRE(log.size() == 1);
  REQUIRE(log[0].find("renamed") != std::string::npos);
  REQUIRE(fs::exists(dir.path() / "roms" / "Game B.bin"));
  REQUIRE_FALSE(fs::exists(dir.path() / "roms" / "Misnamed Set.bin"));

  dater::AuditReport after;
  REQUIRE(dater::audit(dat_path.string(), (dir.path() / "roms").string(), {},
                       after, error));
  REQUIRE(after.correct == 3);
  REQUIRE(after.misnamed == 0);
  REQUIRE(after.bad == 1);
  REQUIRE(after.missing == 1);
}

TEST_CASE("directory-based multi-file sets are audited as one unit") {
  test_util::TempDir dir("dirset");
  const std::string one = "part one\n";
  const std::string two = "part two\n";
  fs::create_directories(dir.path() / "roms" / "Multi Game");
  test_util::write_text(dir.path() / "roms" / "Multi Game" / "one.bin", one);
  test_util::write_text(dir.path() / "roms" / "Multi Game" / "two.bin", two);
  test_util::write_text(dir.path() / "roms" / "extra.bin", "unknown\n");

  const std::string xml =
      "<datafile><header><name>Dir Set</name></header>"
      "<game name=\"Multi Game\"><description>Multi Game</description>"
      "<rom name=\"one.bin\" size=\"" + std::to_string(one.size()) + "\" crc=\"" +
      crc_hex(one) + "\"/>"
      "<rom name=\"two.bin\" size=\"" + std::to_string(two.size()) + "\" crc=\"" +
      crc_hex(two) + "\"/></game></datafile>";
  const auto dat_path = dir.path() / "dir.dat";
  test_util::write_text(dat_path, xml);

  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), (dir.path() / "roms").string(), {},
                       report, error));
  REQUIRE(report.correct == 1);
  REQUIRE(report.missing == 0);
  REQUIRE(report.unknown_paths.size() == 1);
  REQUIRE(report.unknown_paths[0] == "extra.bin");
}

TEST_CASE("misnamed directory sets can be renamed") {
  test_util::TempDir dir("dirrename");
  const std::string content = "directory rom\n";
  fs::create_directories(dir.path() / "roms" / "Wrong Dir");
  test_util::write_text(dir.path() / "roms" / "Wrong Dir" / "a.bin", content);

  const std::string xml =
      "<datafile><header><name>Dir Rename</name></header>"
      "<game name=\"Right Dir\"><description>Right Dir</description>"
      "<rom name=\"a.bin\" size=\"" + std::to_string(content.size()) + "\" crc=\"" +
      crc_hex(content) + "\"/></game></datafile>";
  const auto dat_path = dir.path() / "dir.dat";
  test_util::write_text(dat_path, xml);

  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), (dir.path() / "roms").string(), {},
                       report, error));
  REQUIRE(report.misnamed == 1);
  REQUIRE(report.games[0].suggested_name == "Right Dir");

  std::vector<std::string> log;
  REQUIRE(dater::rename_misnamed(report, true, log, error));
  REQUIRE(fs::exists(dir.path() / "roms" / "Right Dir" / "a.bin"));
  REQUIRE_FALSE(fs::exists(dir.path() / "roms" / "Wrong Dir"));
}

TEST_CASE("non-recursive scans ignore subdirectories") {
  test_util::TempDir dir("norecursive");
  fs::create_directories(dir.path() / "roms" / "Sub");
  test_util::write_text(dir.path() / "roms" / "Sub" / "a.bin", "nested\n");
  const std::string xml =
      "<datafile><header><name>Nested</name></header>"
      "<game name=\"Sub\"><description>Sub</description>"
      "<rom name=\"a.bin\" size=\"7\" crc=\"" +
      crc_hex("nested\n") + "\"/></game></datafile>";
  const auto dat_path = dir.path() / "nested.dat";
  test_util::write_text(dat_path, xml);

  dater::AuditOptions recursive;
  dater::AuditReport with_subdirs;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), (dir.path() / "roms").string(),
                       recursive, with_subdirs, error));
  REQUIRE(with_subdirs.correct == 1);

  dater::AuditOptions top_only;
  top_only.recursive = false;
  dater::AuditReport without_subdirs;
  REQUIRE(dater::audit(dat_path.string(), (dir.path() / "roms").string(),
                       top_only, without_subdirs, error));
  REQUIRE(without_subdirs.missing == 1);
}

TEST_CASE("audit reports a missing DAT and missing folder") {
  dater::AuditReport report;
  std::string error;
  REQUIRE_FALSE(dater::audit("nope.dat", test_util::fixture_dir(), {}, report, error));
  REQUIRE_FALSE(error.empty());

  error.clear();
  REQUIRE_FALSE(dater::audit(test_util::fixture_dir() + "/sample.dat",
                             "no-such-folder", {}, report, error));
  REQUIRE_FALSE(error.empty());
}
