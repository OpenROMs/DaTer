#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "auditor.h"
#include "catch.hpp"
#include "hash.h"
#include "organizer.h"
#include "safe_name.h"
#include "test_util.h"

namespace {

namespace fs = std::filesystem;

std::string crc_hex(const std::string& text) {
  dater::FileHashes hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                    false, false, hashes);
  return dater::crc32_hex(hashes.crc);
}

std::string make_dat(const std::string& dat_name,
                     const std::vector<std::pair<std::string, std::string>>& roms,
                     const std::string& game_name) {
  std::string dat = "<?xml version=\"1.0\"?>\n<datafile>\n  <header><name>" +
                    dat_name + "</name></header>\n  <game name=\"" + game_name +
                    "\">\n";
  for (const auto& rom : roms) {
    dat += "    <rom name=\"" + rom.first + "\" size=\"" +
           std::to_string(rom.second.size()) + "\" crc=\"" +
           crc_hex(rom.second) + "\"/>\n";
  }
  dat += "  </game>\n</datafile>\n";
  return dat;
}

void write_file(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  test_util::write_text(path, text);
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

const dater::OrganizeAction* find_action(const dater::OrganizePlan& plan,
                                         const std::string& game) {
  for (const auto& action : plan.actions) {
    if (action.game == game) return &action;
  }
  return nullptr;
}

dater::AuditReport audit_folder(const fs::path& dat_path, const fs::path& folder) {
  dater::AuditOptions options;
  options.threads = 1;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), folder.string(), options, report,
                       error));
  REQUIRE(error.empty());
  return report;
}

}  // namespace

TEST_CASE("organizer plans canonical paths and dry-run matches the real copy") {
  test_util::TempDir dir("organize_plan");
  const fs::path out = dir.path() / "out";
  dater::AuditReport report =
      audit_folder(test_util::fixture_dir() + "/sample.dat",
                   test_util::fixture_dir() + "/roms");
  dater::OrganizePlan plan =
      dater::plan_organize(report, out.string(), false, false);
  REQUIRE(plan.enabled);
  REQUIRE(plan.system == "Sample DAT");
  REQUIRE(plan.planned == 3);
  REQUIRE(plan.planned_bytes == 284);
  REQUIRE(plan.conflicts == 0);
  REQUIRE(plan.already_organized == 0);

  const auto* game_a = find_action(plan, "Game A");
  const auto* game_b = find_action(plan, "Game B");
  const auto* game_c = find_action(plan, "Game C");
  REQUIRE(game_a != nullptr);
  REQUIRE(game_b != nullptr);
  REQUIRE(game_c != nullptr);
  REQUIRE(game_a->target == (out / "Sample DAT" / "Game A.bin").string());
  REQUIRE(game_b->target == (out / "Sample DAT" / "Game B.bin").string());
  REQUIRE(game_c->target == (out / "Sample DAT" / "Game C.zip").string());

  std::vector<std::string> log;
  std::string error;
  REQUIRE(dater::apply_organize(plan, false, log, error));
  REQUIRE(plan.applied == 0);
  REQUIRE_FALSE(fs::exists(out / "Sample DAT" / "Game A.bin"));
  REQUIRE(fs::exists(test_util::fixture_dir() + "/roms/Game A.bin"));

  REQUIRE(dater::apply_organize(plan, true, log, error));
  REQUIRE(plan.applied == 3);
  REQUIRE(plan.failed == 0);
  REQUIRE(plan.applied_bytes == 284);
  REQUIRE(read_file(out / "Sample DAT" / "Game A.bin") ==
          read_file(test_util::fixture_dir() + "/roms/Game A.bin"));
  REQUIRE(read_file(out / "Sample DAT" / "Game B.bin") ==
          read_file(test_util::fixture_dir() + "/roms/Misnamed Set.bin"));
  REQUIRE(fs::exists(out / "Sample DAT" / "Game C.zip"));

  dater::OrganizePlan second =
      dater::plan_organize(report, out.string(), false, false);
  REQUIRE(second.planned == 0);
  REQUIRE(second.already_organized == 3);
  REQUIRE(second.conflicts == 0);
}

TEST_CASE("organizer reuses the rename sanitizer for DAT names") {
  REQUIRE(dater::safe_filename("a/b\\c") == "a_b_c");
  REQUIRE(dater::safe_filename("..") == "_..");

  test_util::TempDir dir("organize_sanitize");
  const fs::path roms = dir.path() / "roms";
  const std::string content = "canonical-content";
  write_file(roms / "Bad_Name.bin", content);
  const fs::path dat_path = dir.path() / "test.dat";
  test_util::write_text(
      dat_path, make_dat("Test DAT", {{"Bad/Name.bin", content}}, "Bad/Name"));

  dater::AuditReport report = audit_folder(dat_path, roms);
  REQUIRE(report.misnamed == 1);
  dater::OrganizePlan plan =
      dater::plan_organize(report, (dir.path() / "out").string(), false, false);
  REQUIRE(plan.planned == 1);
  const auto* action = find_action(plan, "Bad/Name");
  REQUIRE(action != nullptr);
  REQUIRE(action->target ==
          (dir.path() / "out" / "Test DAT" / "Bad_Name.bin").string());
}

TEST_CASE("organizer plans multi-file directory sets per entry") {
  test_util::TempDir dir("organize_dir");
  const fs::path roms = dir.path() / "roms";
  write_file(roms / "Dir Game" / "one.bin", "one");
  write_file(roms / "Dir Game" / "two.bin", "two");
  const fs::path dat_path = dir.path() / "test.dat";
  test_util::write_text(
      dat_path,
      make_dat("Test DAT", {{"one.bin", "one"}, {"two.bin", "two"}}, "Dir Game"));

  dater::AuditReport report = audit_folder(dat_path, roms);
  REQUIRE(report.correct == 1);
  dater::OrganizePlan plan =
      dater::plan_organize(report, (dir.path() / "out").string(), false, false);
  REQUIRE(plan.planned == 2);
  REQUIRE(find_action(plan, "Dir Game")->target ==
          (dir.path() / "out" / "Test DAT" / "Dir Game" / "one.bin").string());
  REQUIRE(plan.actions[1].target ==
          (dir.path() / "out" / "Test DAT" / "Dir Game" / "two.bin").string());
}

TEST_CASE("organizer reports a different-content conflict without overwriting") {
  test_util::TempDir dir("organize_conflict");
  const fs::path out = dir.path() / "out";
  const fs::path target = out / "Sample DAT" / "Game A.bin";
  write_file(target, "different-content");
  dater::AuditReport report =
      audit_folder(test_util::fixture_dir() + "/sample.dat",
                   test_util::fixture_dir() + "/roms");
  dater::OrganizePlan plan =
      dater::plan_organize(report, out.string(), false, false);
  REQUIRE(plan.planned == 2);
  REQUIRE(plan.conflicts == 1);
  const auto* game_a = find_action(plan, "Game A");
  REQUIRE(game_a != nullptr);
  REQUIRE(game_a->status == dater::OrganizeStatus::Conflict);
  REQUIRE(game_a->error.find("different content") != std::string::npos);

  std::vector<std::string> log;
  std::string error;
  REQUIRE(dater::apply_organize(plan, true, log, error));
  REQUIRE(read_file(target) == "different-content");
  REQUIRE(fs::exists(test_util::fixture_dir() + "/roms/Game A.bin"));
}

TEST_CASE("organizer treats an identical destination as already organized") {
  test_util::TempDir dir("organize_identical");
  const fs::path out = dir.path() / "out";
  const fs::path target = out / "Sample DAT" / "Game A.bin";
  fs::create_directories(target.parent_path());
  fs::copy_file(test_util::fixture_dir() + "/roms/Game A.bin", target);
  dater::AuditReport report =
      audit_folder(test_util::fixture_dir() + "/sample.dat",
                   test_util::fixture_dir() + "/roms");
  dater::OrganizePlan plan =
      dater::plan_organize(report, out.string(), false, false);
  REQUIRE(plan.planned == 2);
  REQUIRE(plan.already_organized == 1);
  const auto* game_a = find_action(plan, "Game A");
  REQUIRE(game_a != nullptr);
  REQUIRE(game_a->status == dater::OrganizeStatus::AlreadyOrganized);
  REQUIRE(game_a->error.empty());

  std::vector<std::string> log;
  std::string error;
  REQUIRE(dater::apply_organize(plan, true, log, error));
  REQUIRE(read_file(target) ==
          read_file(test_util::fixture_dir() + "/roms/Game A.bin"));
  REQUIRE(fs::exists(test_util::fixture_dir() + "/roms/Game A.bin"));
}

TEST_CASE("organizer move removes the source only after verification") {
  test_util::TempDir dir("organize_move");
  const fs::path roms = dir.path() / "roms";
  const fs::path source = roms / "Game.bin";
  const std::string content = "move-content";
  write_file(source, content);
  const fs::path dat_path = dir.path() / "test.dat";
  test_util::write_text(
      dat_path, make_dat("Test DAT", {{"Game.bin", content}}, "Game"));

  dater::AuditReport report = audit_folder(dat_path, roms);
  const fs::path out = dir.path() / "out";
  dater::OrganizePlan plan =
      dater::plan_organize(report, out.string(), false, true);
  REQUIRE(plan.planned == 1);
  std::vector<std::string> log;
  std::string error;
  REQUIRE(dater::apply_organize(plan, true, log, error));
  REQUIRE(plan.applied == 1);
  REQUIRE(plan.actions[0].status == dater::OrganizeStatus::Applied);
  REQUIRE_FALSE(fs::exists(source));
  REQUIRE(read_file(out / "Test DAT" / "Game.bin") == content);
}

TEST_CASE("a failed organize move verification leaves the source untouched") {
  test_util::TempDir dir("organize_rollback");
  const fs::path roms = dir.path() / "roms";
  const fs::path source = roms / "Game.bin";
  const std::string content = "expected-content";
  write_file(source, content);
  const fs::path dat_path = dir.path() / "test.dat";
  test_util::write_text(
      dat_path, make_dat("Test DAT", {{"Game.bin", content}}, "Game"));

  dater::AuditReport report = audit_folder(dat_path, roms);
  const fs::path out = dir.path() / "out";
  dater::OrganizePlan plan =
      dater::plan_organize(report, out.string(), false, true);
  REQUIRE(plan.planned == 1);
  REQUIRE(plan.actions[0].op == dater::FixOp::Move);

  write_file(source, "corrupted-content");
  std::vector<std::string> log;
  std::string error;
  REQUIRE_FALSE(dater::apply_organize(plan, true, log, error));
  REQUIRE(plan.failed == 1);
  REQUIRE(plan.actions[0].status == dater::OrganizeStatus::Failed);
  REQUIRE(plan.actions[0].error.find("verification failed") != std::string::npos);
  REQUIRE(fs::exists(source));
  REQUIRE_FALSE(fs::exists(out / "Test DAT" / "Game.bin"));
}
