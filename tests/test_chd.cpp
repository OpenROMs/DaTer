#include "catch.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "auditor.h"
#include "disc/chd.h"
#include "nlohmann/json.hpp"
#include "test_util.h"

namespace {

std::array<uint8_t, 20> test_sha1() {
  std::array<uint8_t, 20> sha{};
  for (size_t i = 0; i < sha.size(); ++i) {
    sha[i] = static_cast<uint8_t>(0x10 + i);
  }
  return sha;
}

void put_be32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
  bytes[offset] = static_cast<uint8_t>(value >> 24);
  bytes[offset + 1] = static_cast<uint8_t>(value >> 16);
  bytes[offset + 2] = static_cast<uint8_t>(value >> 8);
  bytes[offset + 3] = static_cast<uint8_t>(value);
}

std::vector<uint8_t> make_header(uint32_t version,
                                 const std::array<uint8_t, 20>& sha) {
  std::vector<uint8_t> bytes(124, 0);
  std::memcpy(bytes.data(), "MComprHD", 8);
  put_be32(bytes, 8, version == 4 ? 108 : 124);
  put_be32(bytes, 12, version);
  const size_t sha_offset = version == 4 ? 48 : 84;
  std::memcpy(bytes.data() + sha_offset, sha.data(), sha.size());
  return bytes;
}

void write_header(const std::string& path, const std::vector<uint8_t>& bytes) {
  test_util::write_text(
      path, std::string(reinterpret_cast<const char*>(bytes.data()),
                        bytes.size()));
}

}  // namespace

TEST_CASE("CHD v4 header exposes the embedded SHA1") {
  test_util::TempDir temp("chd_v4");
  const std::string path = (temp.path() / "sample.chd").string();
  write_header(path, make_header(4, test_sha1()));

  dater::ChdHeader header;
  std::string error;
  REQUIRE(dater::read_chd_header(path, header, error) ==
          dater::ChdReadResult::Ok);
  REQUIRE(error.empty());
  REQUIRE(header.version == 4);
  REQUIRE(header.header_length == 108);
  REQUIRE(header.sha1 == "101112131415161718191a1b1c1d1e1f20212223");
}

TEST_CASE("CHD v5 header exposes the embedded SHA1") {
  test_util::TempDir temp("chd_v5");
  const std::string path = (temp.path() / "sample.chd").string();
  write_header(path, make_header(5, test_sha1()));

  dater::ChdHeader header;
  std::string error;
  REQUIRE(dater::read_chd_header(path, header, error) ==
          dater::ChdReadResult::Ok);
  REQUIRE(header.version == 5);
  REQUIRE(header.header_length == 124);
  REQUIRE(header.sha1 == "101112131415161718191a1b1c1d1e1f20212223");

  std::string sha1;
  REQUIRE(dater::chd_sha1(path, sha1, error) == dater::ChdReadResult::Ok);
  REQUIRE(sha1 == header.sha1);
}

TEST_CASE("CHD reader rejects wrong magic cleanly") {
  test_util::TempDir temp("chd_bad_magic");
  const std::string path = (temp.path() / "not-a-chd.bin").string();
  write_header(path, std::vector<uint8_t>(124, 0x41));

  dater::ChdHeader header;
  std::string error;
  REQUIRE(dater::read_chd_header(path, header, error) ==
          dater::ChdReadResult::NotChd);
  REQUIRE(!error.empty());
  REQUIRE(error.find("not a CHD") != std::string::npos);
}

TEST_CASE("CHD reader rejects truncated headers cleanly") {
  test_util::TempDir temp("chd_truncated");
  const std::string path = (temp.path() / "short.chd").string();
  write_header(path, std::vector<uint8_t>(8, 0));

  dater::ChdHeader header;
  std::string error;
  REQUIRE(dater::read_chd_header(path, header, error) ==
          dater::ChdReadResult::Truncated);
  REQUIRE(error.find("truncated") != std::string::npos);
}

TEST_CASE("CHD reader reports unsupported versions instead of crashing") {
  test_util::TempDir temp("chd_unsupported");
  const std::string path = (temp.path() / "future.chd").string();
  write_header(path, make_header(6, test_sha1()));

  dater::ChdHeader header;
  std::string error;
  REQUIRE(dater::read_chd_header(path, header, error) ==
          dater::ChdReadResult::UnsupportedVersion);
  REQUIRE(header.version == 6);
  REQUIRE(error.find("chd version unsupported") != std::string::npos);
}

TEST_CASE("CHD audit matches a DAT disk SHA1 and reports JSON") {
  dater::AuditOptions options;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(test_util::fixture_dir() + "/chd.dat",
                       test_util::fixture_dir() + "/chd", options, report,
                       error));
  REQUIRE(error.empty());
  REQUIRE(report.games.empty());
  REQUIRE(report.disc_paths.size() == 1);
  REQUIRE(report.disc_paths[0] == "sample.chd");
  REQUIRE(report.chd.size() == 1);
  REQUIRE(report.units.empty());
  REQUIRE(report.groups.empty());
  REQUIRE(report.fix_result.actions.empty());

  const dater::ChdFileInfo& info = report.chd.front();
  REQUIRE(info.status == dater::ChdStatus::Matched);
  REQUIRE(info.read_only);
  REQUIRE(info.version == 5);
  REQUIRE(info.header_length == 124);
  REQUIRE(info.sha1 == "101112131415161718191a1b1c1d1e1f20212223");
  REQUIRE(info.matched_game == "Sample CHD");
  REQUIRE(info.matched_name == "sample.chd");
  REQUIRE(info.error.empty());

  const nlohmann::json json = nlohmann::json::parse(dater::render_json(report));
  REQUIRE(json["discs"]["chd"].size() == 1);
  REQUIRE(json["discs"]["chd"][0]["status"] == "matched");
  REQUIRE(json["discs"]["chd"][0]["version"] == 5);
  REQUIRE(json["discs"]["chd"][0]["sha1"] ==
          "101112131415161718191a1b1c1d1e1f20212223");
}

TEST_CASE("CHD audit reports mismatch and unsupported versions without crashing") {
  test_util::TempDir temp("chd_report");
  write_header((temp.path() / "future.chd").string(), make_header(6, test_sha1()));

  std::array<uint8_t, 20> other{};
  for (size_t i = 0; i < other.size(); ++i) {
    other[i] = static_cast<uint8_t>(0x30 + i);
  }
  write_header((temp.path() / "sample.chd").string(), make_header(5, other));

  dater::AuditOptions options;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(test_util::fixture_dir() + "/chd.dat",
                       temp.path().string(), options, report, error));
  REQUIRE(report.chd.size() == 2);

  const dater::ChdFileInfo* future = nullptr;
  const dater::ChdFileInfo* sample = nullptr;
  for (const auto& info : report.chd) {
    if (info.relative == "future.chd") future = &info;
    if (info.relative == "sample.chd") sample = &info;
  }
  REQUIRE(future != nullptr);
  REQUIRE(sample != nullptr);
  REQUIRE(future->status == dater::ChdStatus::UnsupportedVersion);
  REQUIRE(future->version == 6);
  REQUIRE(future->error.find("chd version unsupported") != std::string::npos);
  REQUIRE(sample->status == dater::ChdStatus::Mismatched);
  REQUIRE(sample->expected_sha1 ==
          "101112131415161718191a1b1c1d1e1f20212223");

  const nlohmann::json json = nlohmann::json::parse(dater::render_json(report));
  bool saw_unsupported = false;
  bool saw_mismatched = false;
  for (const auto& item : json["discs"]["chd"]) {
    if (item["status"] == "unsupported_version") saw_unsupported = true;
    if (item["status"] == "mismatched") saw_mismatched = true;
  }
  REQUIRE(saw_unsupported);
  REQUIRE(saw_mismatched);
}

TEST_CASE("ClrMamePro DAT disk blocks parse into the shared model") {
  const std::string text =
      "clrmamepro ( name \"CHD fixture\" )\n"
      "game (\n"
      "  name \"Sample CHD\"\n"
      "  disk ( name sample sha1 101112131415161718191a1b1c1d1e1f20212223 )\n"
      ")\n";
  dater::Dat dat;
  std::string error;
  REQUIRE(dater::parse_clrmamepro_string(text, dat, error));
  REQUIRE(dat.games.size() == 1);
  REQUIRE(dat.games[0].disks.size() == 1);
  REQUIRE(dat.games[0].disks[0].name == "sample");
  REQUIRE(dat.games[0].disks[0].sha1 ==
          "101112131415161718191a1b1c1d1e1f20212223");
}
