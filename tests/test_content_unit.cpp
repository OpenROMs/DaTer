#include "catch.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "content_unit.h"
#include "format_class.h"

TEST_CASE("WholeFileUnit delegates the existing Unit fields") {
  dater::Unit unit;
  unit.path = "/tmp/set.zip";
  unit.relative = "set.zip";
  unit.is_zip = true;
  unit.set_name = "set";
  unit.error = "none";
  dater::Entry entry;
  entry.name = "rom.bin";
  entry.size = 42;
  unit.entries.push_back(entry);

  dater::WholeFileUnit whole;
  whole.data = unit;

  REQUIRE(whole.kind() == dater::ContentKind::WholeFile);
  REQUIRE(whole.path() == unit.path);
  REQUIRE(whole.relative() == unit.relative);
  REQUIRE(whole.set_name() == unit.set_name);
  REQUIRE(whole.error() == unit.error);
  REQUIRE(whole.is_zip());
  REQUIRE_FALSE(whole.is_dir_group());
  REQUIRE(whole.entries().size() == 1);
  REQUIRE(whole.entries()[0].name == "rom.bin");
}

TEST_CASE("ContentUnit wraps a Unit without changing cartridge behavior") {
  dater::Unit unit;
  unit.path = "/tmp/cart.nes";
  unit.relative = "cart.nes";
  unit.set_name = "cart";
  unit.is_dir_group = true;
  dater::Entry entry;
  entry.name = "cart.nes";
  unit.entries.push_back(entry);

  dater::ContentUnit content(unit);

  REQUIRE(content.is_whole_file());
  REQUIRE_FALSE(content.is_blocked());
  REQUIRE(content.kind() == dater::ContentKind::WholeFile);
  REQUIRE(content.path() == unit.path);
  REQUIRE(content.relative() == unit.relative);
  REQUIRE(content.set_name() == unit.set_name);
  REQUIRE(content.is_dir_group());
  REQUIRE_FALSE(content.is_zip());
  REQUIRE(content.entries().size() == 1);
  REQUIRE(content.as_whole_file() != nullptr);
  REQUIRE(content.as_whole_file()->path == unit.path);
  REQUIRE(content.as_blocked() == nullptr);
}

TEST_CASE("BlockedUnit exposes the future disc block model") {
  dater::BlockedUnit blocked;
  blocked.path() = "/tmp/game.iso";
  blocked.relative() = "game.iso";
  blocked.set_name() = "game";
  blocked.block_size = 4096;
  blocked.stride = 8192;
  blocked.payload_offset = 512;
  blocked.total_size = 8192;
  blocked.blocks.push_back(dater::ContentBlock{0, 4096, 0x12345678u, "abc"});

  dater::ContentUnit content(std::move(blocked));

  REQUIRE(content.is_blocked());
  REQUIRE_FALSE(content.is_whole_file());
  REQUIRE(content.kind() == dater::ContentKind::Blocked);
  REQUIRE(content.path() == "/tmp/game.iso");
  REQUIRE(content.relative() == "game.iso");
  REQUIRE(content.set_name() == "game");
  REQUIRE(content.entries().empty());
  REQUIRE(content.as_whole_file() == nullptr);
  REQUIRE(content.as_blocked() != nullptr);
  REQUIRE(content.as_blocked()->block_size == 4096);
  REQUIRE(content.as_blocked()->stride == 8192);
  REQUIRE(content.as_blocked()->blocks.size() == 1);
}

TEST_CASE("format classifier recognizes disc containers and cartridges") {
  const std::vector<std::string> disc_extensions = {
      ".iso", ".rvz", ".wbfs", ".cso", ".gcz", ".nkit", ".nkit.iso", ".nkit.gcz"};
  for (const auto& extension : disc_extensions) {
    REQUIRE(dater::classify_format("Game" + extension) ==
            dater::ContentFormat::Disc);
  }
  REQUIRE(dater::classify_format("Game.ISO") == dater::ContentFormat::Disc);
  REQUIRE(dater::classify_format("Game.NKIT.ISO") ==
          dater::ContentFormat::Disc);

  const std::vector<std::string> cartridge_paths = {
      "Game.zip", "Game.bin", "Game.nes", "Game.sfc"};
  for (const auto& path : cartridge_paths) {
    REQUIRE(dater::classify_format(path) ==
            dater::ContentFormat::Cartridge);
  }

  const uint8_t rvz[] = {'R', 'V', 'Z'};
  const uint8_t wbfs[] = {'W', 'B', 'F', 'S'};
  const uint8_t ciso[] = {'C', 'I', 'S', 'O'};
  REQUIRE(dater::classify_format(rvz, sizeof(rvz)) ==
          dater::ContentFormat::Disc);
  REQUIRE(dater::classify_format(wbfs, sizeof(wbfs)) ==
          dater::ContentFormat::Disc);
  REQUIRE(dater::classify_format(ciso, sizeof(ciso)) ==
          dater::ContentFormat::Disc);

  std::vector<uint8_t> iso(0x8006, 0);
  const char cd001[] = "CD001";
  for (size_t i = 0; i < 5; ++i) iso[0x8001 + i] = static_cast<uint8_t>(cd001[i]);
  REQUIRE(dater::classify_format(iso.data(), iso.size()) ==
          dater::ContentFormat::Disc);
}
