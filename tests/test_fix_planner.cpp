#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "auditor.h"
#include "catch.hpp"
#include "hash.h"
#include "test_util.h"

namespace {

namespace fs = std::filesystem;

std::string crc_hex(const std::string& text) {
  dater::FileHashes hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                    false, false, hashes);
  return dater::crc32_hex(hashes.crc);
}

std::string make_dat(const std::map<std::string, std::vector<std::string>>& sets,
                     const std::map<std::string, std::string>& contents) {
  std::string dat = "<?xml version=\"1.0\"?>\n<datafile>\n  <header><name>FixTest</name></header>\n";
  for (const auto& set : sets) {
    dat += "  <game name=\"" + set.first + "\">\n";
    for (const auto& rom : set.second) {
      const std::string& text = contents.at(rom);
      dat += "    <rom name=\"" + rom + "\" size=\"" +
             std::to_string(text.size()) + "\" crc=\"" + crc_hex(text) +
             "\"/>\n";
    }
    dat += "  </game>\n";
  }
  dat += "</datafile>\n";
  return dat;
}

void write_file(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  test_util::write_text(path, text);
}

bool file_has_content(const fs::path& path, const std::string& expected) {
  dater::FileHashes hashes;
  std::string error;
  if (!dater::hash_file(path.string(), false, false, hashes, error)) return false;
  return hashes.size == expected.size() &&
         dater::crc32_hex(hashes.crc) == crc_hex(expected);
}

}  // namespace

TEST_CASE("dedup planner reclaims duplicates across parent and clone sets") {
  test_util::TempDir dir("dedup_fix");
  const fs::path root = dir.path() / "roms";
  const std::string shared = "shared-content";
  const std::string parent = "parent-content";
  const std::string clone = "clone-content";

  write_file(root / "Parent" / "shared.bin", shared);
  write_file(root / "Parent" / "parent.bin", parent);
  write_file(root / "Clone" / "shared.bin", shared);
  write_file(root / "Clone" / "clone.bin", clone);
  write_file(root / "Extra" / "shared.bin", shared);

  const std::map<std::string, std::vector<std::string>> sets = {
      {"Parent", {"shared.bin", "parent.bin"}},
      {"Clone", {"shared.bin", "clone.bin"}}};
  const std::map<std::string, std::string> contents = {
      {"shared.bin", shared}, {"parent.bin", parent}, {"clone.bin", clone}};
  const fs::path dat_path = dir.path() / "fix.dat";
  test_util::write_text(dat_path, make_dat(sets, contents));

  dater::AuditOptions options;
  options.dedup = true;
  options.threads = 1;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), root.string(), options, report,
                       error));
  REQUIRE(error.empty());
  REQUIRE(report.correct == 2);
  REQUIRE(report.dedup.groups == 1);
  REQUIRE(report.dedup.duplicate_entries == 2);
  REQUIRE(report.dedup.duplicate_bytes == shared.size() * 2);
  REQUIRE(report.dedup.reclaimable_bytes == shared.size() * 2);
  REQUIRE(report.dedup.repack_required_bytes == 0);

  dater::FixResult plan = dater::plan_fixes(report, true, false);
  REQUIRE(plan.planned_reclaimed_bytes == report.dedup.reclaimable_bytes);
  REQUIRE(plan.actions.size() == 2);

  std::vector<std::string> log;
  std::string fix_error;
  REQUIRE(dater::apply_fixes(plan, false, log, fix_error));
  REQUIRE(plan.applied == 0);
  REQUIRE(fs::exists(root / "Extra" / "shared.bin"));

  log.clear();
  REQUIRE(dater::apply_fixes(plan, true, log, fix_error));
  REQUIRE(plan.failed == 0);
  REQUIRE(plan.reclaimed_bytes == report.dedup.reclaimable_bytes);
  REQUIRE_FALSE(fs::exists(root / "Extra" / "shared.bin"));

  REQUIRE(fs::exists(root / "Parent" / "shared.bin"));
  REQUIRE(fs::exists(root / "Clone" / "shared.bin"));
  REQUIRE(fs::equivalent(root / "Parent" / "shared.bin",
                         root / "Clone" / "shared.bin"));
  REQUIRE(file_has_content(root / "Parent" / "shared.bin", shared));
  REQUIRE(file_has_content(root / "Clone" / "shared.bin", shared));
  REQUIRE(file_has_content(root / "Parent" / "parent.bin", parent));
  REQUIRE(file_has_content(root / "Clone" / "clone.bin", clone));

  dater::AuditReport after;
  REQUIRE(dater::audit(dat_path.string(), root.string(), options, after, error));
  REQUIRE(after.correct == 2);
  REQUIRE(after.missing == 0);
  REQUIRE(after.bad == 0);
}

TEST_CASE("a failed move verification leaves the source untouched") {
  test_util::TempDir dir("failed_move");
  const fs::path source = dir.path() / "source.bin";
  const fs::path target = dir.path() / "target.bin";
  write_file(source, "source-content");

  dater::FixResult result;
  dater::FixAction action;
  action.op = dater::FixOp::Move;
  action.source = source.string();
  action.target = target.string();
  action.bytes = 14;
  action.expected.has_size = true;
  action.expected.size = 14;
  action.expected.crc = "00000000";
  result.actions.push_back(action);

  std::vector<std::string> log;
  std::string error;
  REQUIRE_FALSE(dater::apply_fixes(result, true, log, error));
  REQUIRE(result.failed == 1);
  REQUIRE(fs::exists(source));
  REQUIRE_FALSE(fs::exists(target));
  REQUIRE(result.actions[0].error.find("verification failed") !=
          std::string::npos);
}

TEST_CASE("a failed canonical verification blocks duplicate deletion") {
  test_util::TempDir dir("failed_delete");
  const fs::path canonical = dir.path() / "canonical.bin";
  const fs::path duplicate = dir.path() / "duplicate.bin";
  write_file(canonical, "canonical-content");
  write_file(duplicate, "canonical-content");

  dater::FixResult result;
  dater::FixAction action;
  action.op = dater::FixOp::Delete;
  action.source = canonical.string();
  action.target = duplicate.string();
  action.bytes = 17;
  action.expected.has_size = true;
  action.expected.size = 17;
  action.expected.crc = "00000000";
  result.actions.push_back(action);

  std::vector<std::string> log;
  std::string error;
  REQUIRE_FALSE(dater::apply_fixes(result, true, log, error));
  REQUIRE(result.failed == 1);
  REQUIRE(fs::exists(canonical));
  REQUIRE(fs::exists(duplicate));
  REQUIRE(result.actions[0].error.find("canonical copy failed verification") !=
          std::string::npos);
}

TEST_CASE("dedup planner repairs a bad multi-ROM directory set in place") {
  test_util::TempDir dir("bad_repair");
  const fs::path root = dir.path() / "roms";
  const std::string content_a = "correct-a";
  const std::string content_b = "correct-b";
  const std::string bad_a = "wrong-a!!";
  const std::string bad_b = "wrong-b!!";

  write_file(root / "BadGame" / "a.bin", bad_a);
  write_file(root / "BadGame" / "b.bin", bad_b);
  write_file(root / "Staging" / "a.bin", content_a);
  write_file(root / "Other" / "b.bin", content_b);

  const std::map<std::string, std::vector<std::string>> sets = {
      {"BadGame", {"a.bin", "b.bin"}}};
  const std::map<std::string, std::string> contents = {
      {"a.bin", content_a}, {"b.bin", content_b}};
  const fs::path dat_path = dir.path() / "bad.dat";
  test_util::write_text(dat_path, make_dat(sets, contents));

  dater::AuditOptions options;
  options.dedup = true;
  options.threads = 1;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), root.string(), options, report,
                       error));
  REQUIRE(report.bad == 1);
  REQUIRE(report.games[0].fixable);

  dater::FixResult plan = dater::plan_fixes(report, false, false);
  REQUIRE(plan.actions.size() == 2);
  for (const auto& action : plan.actions) {
    REQUIRE(action.op == dater::FixOp::Copy);
    REQUIRE(action.replace);
    REQUIRE(action.target.find("BadGame") != std::string::npos);
  }

  std::vector<std::string> log;
  std::string fix_error;
  REQUIRE(dater::apply_fixes(plan, true, log, fix_error));
  REQUIRE(plan.failed == 0);
  REQUIRE(file_has_content(root / "BadGame" / "a.bin", content_a));
  REQUIRE(file_has_content(root / "BadGame" / "b.bin", content_b));

  dater::AuditReport after;
  REQUIRE(dater::audit(dat_path.string(), root.string(), options, after, error));
  REQUIRE(after.correct == 1);
  REQUIRE(after.bad == 0);
}

TEST_CASE("dedup planner blocks repair of a bad ZIP instead of repacking it") {
  test_util::TempDir dir("bad_zip");
  const fs::path root = dir.path() / "roms";
  const std::string content_a = "correct-a";
  const std::string content_b = "correct-b";
  fs::create_directories(root);
  REQUIRE(test_util::make_zip(
      root / "BadZip.zip",
      {{"a.bin", "wrong-a!!"}, {"b.bin", "wrong-b!!"}}));
  write_file(root / "Staging" / "a.bin", content_a);
  write_file(root / "Other" / "b.bin", content_b);

  const std::map<std::string, std::vector<std::string>> sets = {
      {"BadZip", {"a.bin", "b.bin"}}};
  const std::map<std::string, std::string> contents = {
      {"a.bin", content_a}, {"b.bin", content_b}};
  const fs::path dat_path = dir.path() / "bad_zip.dat";
  test_util::write_text(dat_path, make_dat(sets, contents));

  dater::AuditOptions options;
  options.dedup = true;
  options.threads = 1;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), root.string(), options, report,
                       error));
  REQUIRE(report.bad == 1);
  REQUIRE(report.games[0].fixable);

  dater::FixResult plan = dater::plan_fixes(report, false, false);
  REQUIRE(plan.actions.size() == 1);
  REQUIRE(plan.actions[0].strategy == "blocked");
  REQUIRE(plan.actions[0].error.find("repacking a ZIP") != std::string::npos);

  std::vector<std::string> log;
  std::string fix_error;
  REQUIRE_FALSE(dater::apply_fixes(plan, true, log, fix_error));
  REQUIRE(plan.failed == 1);
  REQUIRE(fs::exists(root / "BadZip.zip"));
}
