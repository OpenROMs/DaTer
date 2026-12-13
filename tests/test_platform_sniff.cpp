#include "catch.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "auditor.h"
#include "disc/platform_sniff.h"
#include "format_class.h"
#include "nlohmann/json.hpp"
#include "test_util.h"

namespace {

std::vector<uint8_t> blank(size_t size = 4096) {
  return std::vector<uint8_t>(size, 0);
}

void put(std::vector<uint8_t>& bytes, size_t offset, const char* text) {
  const size_t length = std::strlen(text);
  REQUIRE(offset + length <= bytes.size());
  std::memcpy(bytes.data() + offset, text, length);
}

}  // namespace

TEST_CASE("platform sniffer detects both Saturn signatures") {
  std::vector<uint8_t> first = blank();
  put(first, 0x10, "SEGA SEGASATURN");
  REQUIRE(dater::sniff_platform_bytes(first.data(), first.size()) ==
          dater::PlatformHint::Saturn);

  std::vector<uint8_t> second = blank();
  put(second, 0x00, "SEGA SATURN ");
  REQUIRE(dater::sniff_platform_bytes(second.data(), second.size()) ==
          dater::PlatformHint::Saturn);
}

TEST_CASE("platform sniffer detects both Sega CD signatures") {
  std::vector<uint8_t> first = blank();
  put(first, 0x10, "SEGADISCSYSTEM");
  REQUIRE(dater::sniff_platform_bytes(first.data(), first.size()) ==
          dater::PlatformHint::SegaCd);

  std::vector<uint8_t> second = blank();
  put(second, 0x00, "SEGA_CD");
  REQUIRE(dater::sniff_platform_bytes(second.data(), second.size()) ==
          dater::PlatformHint::SegaCd);
}

TEST_CASE("platform sniffer detects PC-Engine CD and Neo Geo CD in their windows") {
  std::vector<uint8_t> pce = blank();
  put(pce, 0x100, "PC Engine CD-ROM SYSTEM");
  REQUIRE(dater::sniff_platform_bytes(pce.data(), pce.size()) ==
          dater::PlatformHint::PcEngineCd);

  std::vector<uint8_t> neo = blank();
  put(neo, 0x400, "NEO-GEO CD");
  REQUIRE(dater::sniff_platform_bytes(neo.data(), neo.size()) ==
          dater::PlatformHint::NeogeoCd);

  std::vector<uint8_t> outside_pce = blank();
  put(outside_pce, 0x900, "PC Engine CD-ROM SYSTEM");
  REQUIRE_FALSE(dater::sniff_platform_bytes(outside_pce.data(),
                                            outside_pce.size()));
}

TEST_CASE("generic files return no platform hint") {
  std::vector<uint8_t> generic = blank();
  put(generic, 0, "generic-rom-data");
  REQUIRE_FALSE(dater::sniff_platform_bytes(generic.data(), generic.size()));
  REQUIRE_FALSE(dater::sniff_platform_bytes(nullptr, 0));

  REQUIRE_FALSE(
      dater::sniff_platform(test_util::fixture_dir() + "/platform/generic.bin"));
  REQUIRE(dater::sniff_platform(test_util::fixture_dir() + "/platform/saturn.bin") ==
          dater::PlatformHint::Saturn);
}

TEST_CASE("platform hints augment JSON without changing format classification") {
  REQUIRE(dater::classify_format("game.bin") == dater::ContentFormat::Cartridge);
  REQUIRE(dater::classify_format("game.iso") == dater::ContentFormat::Disc);
  REQUIRE(dater::classify_format("game.chd") == dater::ContentFormat::Disc);

  dater::AuditOptions options;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(test_util::fixture_dir() + "/sample.dat",
                       test_util::fixture_dir() + "/platform", options, report,
                       error));
  REQUIRE(error.empty());
  REQUIRE(report.platform_hints.size() == 1);
  REQUIRE(report.platform_hints[0].path == "saturn.bin");
  REQUIRE(report.platform_hints[0].platform == dater::PlatformHint::Saturn);
  REQUIRE(std::string(dater::platform_hint_name(report.platform_hints[0].platform)) ==
          "saturn");

  const nlohmann::json json = nlohmann::json::parse(dater::render_json(report));
  REQUIRE(json["platform_hints"].size() == 1);
  REQUIRE(json["platform_hints"][0]["path"] == "saturn.bin");
  REQUIRE(json["platform_hints"][0]["platform"] == "saturn");
  REQUIRE(json["platform_hints"][0]["label"] == "Sega Saturn");
}

TEST_CASE("platform hints leave GameCube and CHD reports untouched") {
  dater::AuditOptions options;
  dater::AuditReport gamecube;
  dater::AuditReport chd;
  std::string error;
  REQUIRE(dater::audit(test_util::fixture_dir() + "/gamecube.dat",
                       test_util::fixture_dir() + "/gamecube", options,
                       gamecube, error));
  REQUIRE(gamecube.gamecube.size() == 1);
  REQUIRE(gamecube.platform_hints.empty());

  REQUIRE(dater::audit(test_util::fixture_dir() + "/chd.dat",
                       test_util::fixture_dir() + "/chd", options, chd, error));
  REQUIRE(chd.chd.size() == 1);
  REQUIRE(chd.platform_hints.empty());
}
