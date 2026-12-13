#include "catch.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "auditor.h"
#include "common.h"
#include "dedup.h"
#include "hash.h"
#include "zip.h"
#include "zip_writer.h"

namespace {

namespace fs = std::filesystem;

struct TempDir {
  fs::path path;

  TempDir() {
    static std::atomic<unsigned> counter{0};
    path = fs::temp_directory_path() /
           ("dater-zip-writer-" + std::to_string(counter.fetch_add(1) + 1));
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
};

uint16_t read_u16(const std::string& bytes, size_t offset) {
  REQUIRE(offset + 2 <= bytes.size());
  return static_cast<uint16_t>(
      static_cast<unsigned char>(bytes[offset]) |
      (static_cast<unsigned char>(bytes[offset + 1]) << 8));
}

uint32_t read_u32(const std::string& bytes, size_t offset) {
  REQUIRE(offset + 4 <= bytes.size());
  return static_cast<uint32_t>(
      static_cast<unsigned char>(bytes[offset]) |
      (static_cast<unsigned char>(bytes[offset + 1]) << 8) |
      (static_cast<unsigned char>(bytes[offset + 2]) << 16) |
      (static_cast<unsigned char>(bytes[offset + 3]) << 24));
}

void append_u16(std::string& out, uint16_t value) {
  out.push_back(static_cast<char>(value & 0xFF));
  out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

void append_u32(std::string& out, uint32_t value) {
  out.push_back(static_cast<char>(value & 0xFF));
  out.push_back(static_cast<char>((value >> 8) & 0xFF));
  out.push_back(static_cast<char>((value >> 16) & 0xFF));
  out.push_back(static_cast<char>((value >> 24) & 0xFF));
}

std::string crc32_hex_string(const std::string& data) {
  dater::Crc32 crc;
  crc.update(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  return dater::crc32_hex(crc.final());
}

void write_text(const fs::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  REQUIRE(out);
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

const dater::GameResult* find_game(const dater::AuditReport& report,
                                   const std::string& name) {
  for (const auto& game : report.games) {
    if (game.game.name == name) return &game;
  }
  return nullptr;
}

std::string dat_for_two_roms(const std::string& game_name,
                             const std::string& rom_a,
                             const std::string& content_a,
                             const std::string& rom_b,
                             const std::string& content_b) {
  std::string xml = "<datafile><header><name>Zip writer test</name></header>";
  xml += "<game name=\"" + game_name + "\"><description>" + game_name +
         "</description>";
  xml += "<rom name=\"" + rom_a + "\" size=\"" +
         std::to_string(content_a.size()) + "\" crc=\"" +
         crc32_hex_string(content_a) + "\"/>";
  xml += "<rom name=\"" + rom_b + "\" size=\"" +
         std::to_string(content_b.size()) + "\" crc=\"" +
         crc32_hex_string(content_b) + "\"/>";
  xml += "</game></datafile>";
  return xml;
}

}  // namespace

TEST_CASE("canonical ZIP layout has a fixed empty-entry central directory") {
  TempDir temp;
  const fs::path empty = temp.path / "empty.bin";
  write_text(empty, "");
  const fs::path zip = temp.path / "canonical.zip";

  dater::ZipSource source;
  source.name = "empty.bin";
  source.path = dater::to_utf8(empty);
  source.has_expected = true;
  source.expected_size = 0;
  source.expected_crc = 0;

  std::string error;
  REQUIRE(dater::zip_write_canonical(dater::to_utf8(zip), {source}, error));
  REQUIRE(error.empty());

  const std::vector<uint8_t> raw = dater::read_file(zip);
  const std::string bytes(raw.begin(), raw.end());

  REQUIRE(read_u32(bytes, 0) == 0x04034b50u);
  REQUIRE(read_u16(bytes, 4) == 20);
  REQUIRE(read_u16(bytes, 6) == 0x0002);
  REQUIRE(read_u16(bytes, 8) == 8);
  REQUIRE(read_u16(bytes, 10) == 0xBC00);
  REQUIRE(read_u16(bytes, 12) == 0x2198);
  REQUIRE(read_u32(bytes, 14) == 0);
  REQUIRE(read_u32(bytes, 18) == 2);
  REQUIRE(read_u32(bytes, 22) == 0);
  REQUIRE(read_u16(bytes, 26) == 9);
  REQUIRE(read_u16(bytes, 28) == 0);
  REQUIRE(bytes.substr(30, 9) == "empty.bin");
  REQUIRE(static_cast<unsigned char>(bytes[39]) == 0x03);
  REQUIRE(static_cast<unsigned char>(bytes[40]) == 0x00);

  const size_t central_offset = 41;
  REQUIRE(read_u32(bytes, central_offset) == 0x02014b50u);
  REQUIRE(read_u16(bytes, central_offset + 4) == 0);
  REQUIRE(read_u16(bytes, central_offset + 6) == 20);
  REQUIRE(read_u16(bytes, central_offset + 8) == 0x0002);
  REQUIRE(read_u16(bytes, central_offset + 10) == 8);
  REQUIRE(read_u16(bytes, central_offset + 12) == 0xBC00);
  REQUIRE(read_u16(bytes, central_offset + 14) == 0x2198);
  REQUIRE(read_u32(bytes, central_offset + 16) == 0);
  REQUIRE(read_u32(bytes, central_offset + 20) == 2);
  REQUIRE(read_u32(bytes, central_offset + 24) == 0);
  REQUIRE(read_u16(bytes, central_offset + 28) == 9);
  REQUIRE(read_u16(bytes, central_offset + 30) == 0);
  REQUIRE(read_u16(bytes, central_offset + 32) == 0);
  REQUIRE(read_u16(bytes, central_offset + 34) == 0);
  REQUIRE(read_u16(bytes, central_offset + 36) == 0);
  REQUIRE(read_u32(bytes, central_offset + 38) == 0);
  REQUIRE(read_u32(bytes, central_offset + 42) == 0);
  REQUIRE(bytes.substr(central_offset + 46, 9) == "empty.bin");

  std::string expected;
  append_u32(expected, 0x02014b50u);
  append_u16(expected, 0);
  append_u16(expected, 20);
  append_u16(expected, 0x0002);
  append_u16(expected, 8);
  append_u16(expected, 0xBC00);
  append_u16(expected, 0x2198);
  append_u32(expected, 0);
  append_u32(expected, 2);
  append_u32(expected, 0);
  append_u16(expected, 9);
  append_u16(expected, 0);
  append_u16(expected, 0);
  append_u16(expected, 0);
  append_u16(expected, 0);
  append_u32(expected, 0);
  append_u32(expected, 0);
  expected += "empty.bin";
  REQUIRE(bytes.substr(central_offset, expected.size()) == expected);

  const size_t eocd = central_offset + expected.size();
  REQUIRE(read_u32(bytes, eocd) == 0x06054b50u);
  REQUIRE(read_u16(bytes, eocd + 8) == 1);
  REQUIRE(read_u16(bytes, eocd + 10) == 1);
  REQUIRE(read_u32(bytes, eocd + 12) == expected.size());
  REQUIRE(read_u32(bytes, eocd + 16) == central_offset);
  REQUIRE(read_u16(bytes, eocd + 20) == 22);
  const std::string expected_comment =
      "TORRENTZIPPED-" + dater::upper_ascii(crc32_hex_string(expected));
  REQUIRE(bytes.substr(eocd + 22, 22) == expected_comment);

  std::vector<dater::ZipEntryMeta> entries;
  REQUIRE(dater::zip_list_meta(dater::to_utf8(zip), entries, error));
  REQUIRE(entries.size() == 1);
  REQUIRE(entries[0].name == "empty.bin");
  REQUIRE(entries[0].size == 0);
  REQUIRE(entries[0].crc == 0);
  REQUIRE(dater::zip_verify_sources(dater::to_utf8(zip), {source}, error));
}

TEST_CASE("canonical ZIP order normalizes separators and is deterministic") {
  TempDir temp;
  write_text(temp.path / "a.bin", "a");
  write_text(temp.path / "A.bin", "A");
  write_text(temp.path / "b.bin", "b");

  std::vector<dater::ZipSource> sources;
  sources.push_back({"b.bin", dater::to_utf8(temp.path / "b.bin"), "", 0, 0, false, ""});
  sources.push_back({"A.bin", dater::to_utf8(temp.path / "A.bin"), "", 0, 0, false, ""});
  sources.push_back({"a.bin", dater::to_utf8(temp.path / "a.bin"), "", 0, 0, false, ""});
  sources.push_back({"dir\\x.bin", dater::to_utf8(temp.path / "a.bin"), "", 0, 0,
                     false, ""});

  const fs::path first = temp.path / "first.zip";
  const fs::path second = temp.path / "second.zip";
  std::string error;
  REQUIRE(dater::zip_write_canonical(dater::to_utf8(first), sources, error));
  REQUIRE(dater::zip_write_canonical(dater::to_utf8(second), sources, error));
  REQUIRE(dater::zip_is_byte_identical_to_reference(
      dater::to_utf8(first), dater::to_utf8(second), error));

  std::vector<dater::ZipEntryMeta> entries;
  REQUIRE(dater::zip_list_meta(dater::to_utf8(first), entries, error));
  REQUIRE(entries.size() == 4);
  REQUIRE(entries[0].name == "A.bin");
  REQUIRE(entries[1].name == "a.bin");
  REQUIRE(entries[2].name == "b.bin");
  REQUIRE(entries[3].name == "dir/x.bin");
}

TEST_CASE("repack round trip turns two ZIP sources into a correct set") {
  TempDir temp;
  const fs::path roms = temp.path / "roms";
  fs::create_directories(roms);
  const std::string content_a = "alpha";
  const std::string content_b = "beta";
  write_text(temp.path / "a.bin", content_a);
  write_text(temp.path / "b.bin", content_b);

  std::string error;
  REQUIRE(dater::zip_write_canonical(
      dater::to_utf8(roms / "source1.zip"),
      {{"a.bin", dater::to_utf8(temp.path / "a.bin"), "", 0, 0, false, ""}}, error));
  REQUIRE(dater::zip_write_canonical(
      dater::to_utf8(roms / "source2.zip"),
      {{"b.bin", dater::to_utf8(temp.path / "b.bin"), "", 0, 0, false, ""}}, error));

  const fs::path dat = temp.path / "test.dat";
  write_text(dat, dat_for_two_roms("Combined", "a.bin", content_a, "b.bin",
                                   content_b));

  dater::AuditOptions options;
  options.dedup = true;
  dater::AuditReport report;
  REQUIRE(dater::audit(dater::to_utf8(dat), dater::to_utf8(roms), options, report, error));
  const dater::GameResult* before = find_game(report, "Combined");
  REQUIRE(before != nullptr);
  REQUIRE(before->status == dater::SetStatus::Missing);
  REQUIRE(before->fixable);

  dater::FixResult plan = dater::plan_fixes(report, false, false, true);
  REQUIRE(plan.actions.size() == 1);
  REQUIRE(plan.actions[0].op == dater::FixOp::Repack);
  REQUIRE(plan.actions[0].repack_sources.size() == 2);
  REQUIRE(plan.actions[0].target == dater::to_utf8(roms / "Combined.zip"));

  std::vector<std::string> log;
  REQUIRE(dater::apply_fixes(plan, true, log, error));
  REQUIRE(plan.applied == 1);
  REQUIRE(plan.repacked == 1);
  REQUIRE(plan.failed == 0);
  REQUIRE(fs::is_regular_file(roms / "Combined.zip"));
  REQUIRE(fs::is_regular_file(roms / "source1.zip"));
  REQUIRE(fs::is_regular_file(roms / "source2.zip"));

  dater::AuditReport after;
  REQUIRE(dater::audit(dater::to_utf8(dat), dater::to_utf8(roms), options, after, error));
  const dater::GameResult* repaired = find_game(after, "Combined");
  REQUIRE(repaired != nullptr);
  REQUIRE(repaired->status == dater::SetStatus::Correct);
}

TEST_CASE("bad ZIP repair repacks correct entries and leaves other zips alone") {
  TempDir temp;
  const fs::path roms = temp.path / "roms";
  fs::create_directories(roms);
  const std::string content_a = "alpha";
  const std::string content_b = "beta";
  const std::string wrong_b = "wrong";
  write_text(temp.path / "a.bin", content_a);
  write_text(temp.path / "b.bin", content_b);
  write_text(temp.path / "wrong.bin", wrong_b);

  std::string error;
  REQUIRE(dater::zip_write_canonical(
      dater::to_utf8(roms / "Bad.zip"),
      {{"a.bin", dater::to_utf8(temp.path / "a.bin"), "", 0, 0, false, ""},
       {"b.bin", dater::to_utf8(temp.path / "wrong.bin"), "", 0, 0, false, ""}},
      error));
  REQUIRE(dater::zip_write_canonical(
      dater::to_utf8(roms / "source.zip"),
      {{"b.bin", dater::to_utf8(temp.path / "b.bin"), "", 0, 0, false, ""}}, error));

  const fs::path dat = temp.path / "test.dat";
  write_text(dat, dat_for_two_roms("Bad", "a.bin", content_a, "b.bin",
                                   content_b));

  dater::AuditOptions options;
  options.dedup = true;
  dater::AuditReport report;
  REQUIRE(dater::audit(dater::to_utf8(dat), dater::to_utf8(roms), options, report, error));
  const dater::GameResult* before = find_game(report, "Bad");
  REQUIRE(before != nullptr);
  REQUIRE(before->status == dater::SetStatus::Bad);
  REQUIRE(before->fixable);

  dater::FixResult plan = dater::plan_fixes(report, false, false, true);
  REQUIRE(plan.actions.size() == 1);
  REQUIRE(plan.actions[0].op == dater::FixOp::Repack);
  REQUIRE(plan.actions[0].target == dater::to_utf8(roms / "Bad.zip"));

  std::vector<std::string> log;
  REQUIRE(dater::apply_fixes(plan, true, log, error));
  REQUIRE(plan.repacked == 1);
  REQUIRE(plan.failed == 0);
  REQUIRE(fs::is_regular_file(roms / "source.zip"));

  dater::AuditReport after;
  REQUIRE(dater::audit(dater::to_utf8(dat), dater::to_utf8(roms), options, after, error));
  const dater::GameResult* repaired = find_game(after, "Bad");
  REQUIRE(repaired != nullptr);
  REQUIRE(repaired->status == dater::SetStatus::Correct);
}

TEST_CASE("repack verification mismatch rolls back and leaves the target intact") {
  TempDir temp;
  const fs::path target = temp.path / "Bad.zip";
  const fs::path source = temp.path / "source.bin";
  write_text(target, "original zip bytes");
  write_text(source, "actual content");

  dater::FixAction action;
  action.op = dater::FixOp::Repack;
  action.target = dater::to_utf8(target);
  action.strategy = "repack";
  action.replace = true;
  dater::ZipSource expected_source;
  expected_source.name = "expected.bin";
  expected_source.path = dater::to_utf8(source);
  expected_source.expected_size = 999;
  expected_source.expected_crc = 0x12345678u;
  expected_source.has_expected = true;
  action.repack_sources.push_back(expected_source);

  dater::FixResult result;
  result.actions.push_back(action);
  std::vector<std::string> log;
  std::string error;
  REQUIRE_FALSE(dater::apply_fixes(result, true, log, error));
  REQUIRE(result.failed == 1);
  REQUIRE(result.repacked == 0);
  REQUIRE(dater::read_file(target) ==
          std::vector<uint8_t>({'o', 'r', 'i', 'g', 'i', 'n', 'a', 'l', ' ',
                                'z', 'i', 'p', ' ', 'b', 'y', 't', 'e', 's'}));
  REQUIRE(dater::read_file(source) ==
          std::vector<uint8_t>({'a', 'c', 't', 'u', 'a', 'l', ' ', 'c', 'o',
                                'n', 't', 'e', 'n', 't'}));
}
