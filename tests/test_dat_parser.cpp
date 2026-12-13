#include <string>

#include "catch.hpp"
#include "dat_parser.h"
#include "test_util.h"

namespace {

const dater::Game* find_game(const dater::Dat& dat, const std::string& name) {
  for (const auto& game : dat.games) {
    if (game.name == name) return &game;
  }
  return nullptr;
}

}  // namespace

TEST_CASE("Logiqx fixture parses into the shared model") {
  const std::string path = test_util::fixture_dir() + "/sample.dat";
  dater::Dat dat;
  std::string error;
  REQUIRE(dater::parse_dat_file(path, dat, error));
  REQUIRE(error.empty());
  REQUIRE(dat.name == "Sample DAT");
  REQUIRE(dat.version == "1.0");
  REQUIRE(dat.description.find(" & ") != std::string::npos);
  REQUIRE(dat.games.size() == 5);

  const dater::Game* game_a = find_game(dat, "Game A");
  REQUIRE(game_a != nullptr);
  REQUIRE(game_a->roms.size() == 1);
  REQUIRE(game_a->roms[0].name == "Game A.bin");
  REQUIRE(game_a->roms[0].has_size);
  REQUIRE(game_a->roms[0].size == 20);
  REQUIRE(game_a->roms[0].crc == "cb46e51e");
  REQUIRE(game_a->roms[0].md5 == "37500bbb5dd1940277210c01849197d6");
  REQUIRE(game_a->roms[0].sha1 == "1abca87a754f6adf466f6a82d148f74f9a2cf6ae");

  const dater::Game* game_c = find_game(dat, "Game C");
  REQUIRE(game_c != nullptr);
  REQUIRE(game_c->roms.size() == 2);
  REQUIRE(game_c->roms[1].name == "c2.bin");
}

TEST_CASE("ClrMamePro fixture parses into the same model") {
  const std::string path = test_util::fixture_dir() + "/sample_cmp.dat";
  dater::Dat dat;
  std::string error;
  REQUIRE(dater::parse_dat_file(path, dat, error));
  REQUIRE(error.empty());
  REQUIRE(dat.name == "Sample CMP DAT");
  REQUIRE(dat.version == "1.0");
  REQUIRE(dat.games.size() == 5);
  const dater::Game* game_b = find_game(dat, "Game B");
  REQUIRE(game_b != nullptr);
  REQUIRE(game_b->roms.size() == 1);
  REQUIRE(game_b->roms[0].crc == "e06bb6dd");
  REQUIRE(game_b->roms[0].size == 20);
}

TEST_CASE("Logiqx parser accepts machine elements and normalises checksums") {
  const std::string xml =
      "<datafile><header><name>X</name></header>"
      "<machine name=\"M\"><description>M desc</description>"
      "<rom name=\"m.bin\" size=\"4\" crc=\"0XABC\" md5=\"D41D8CD98F00B204E9800998ECF8427E\"/>"
      "</machine></datafile>";
  dater::Dat dat;
  std::string error;
  REQUIRE(dater::parse_logiqx_string(xml, dat, error));
  REQUIRE(dat.games.size() == 1);
  REQUIRE(dat.games[0].name == "M");
  REQUIRE(dat.games[0].description == "M desc");
  REQUIRE(dat.games[0].roms[0].crc == "00000abc");
  REQUIRE(dat.games[0].roms[0].md5 == "d41d8cd98f00b204e9800998ecf8427e");
}

TEST_CASE("ClrMamePro parser handles unquoted values and comments") {
  const std::string text =
      "# leading comment\n"
      "clrmamepro ( name Test description \"A test\" )\n"
      "game ( name Game1 rom ( name a.bin size 12 crc 1234ABCD ) "
      "rom ( name b.bin size 3 crc 00000001 ) )\n";
  dater::Dat dat;
  std::string error;
  REQUIRE(dater::parse_clrmamepro_string(text, dat, error));
  REQUIRE(dat.name == "Test");
  REQUIRE(dat.games.size() == 1);
  REQUIRE(dat.games[0].name == "Game1");
  REQUIRE(dat.games[0].roms.size() == 2);
  REQUIRE(dat.games[0].roms[0].crc == "1234abcd");
  REQUIRE(dat.games[0].roms[1].size == 3);
}

TEST_CASE("format detection distinguishes XML and ClrMamePro") {
  std::string error;
  REQUIRE(dater::detect_dat_format(test_util::fixture_dir() + "/sample.dat", error) ==
          dater::DatFormat::LogiqxXml);
  REQUIRE(dater::detect_dat_format(test_util::fixture_dir() + "/sample_cmp.dat",
                                   error) == dater::DatFormat::ClrMamePro);
  REQUIRE(dater::detect_dat_format("missing.dat", error) == dater::DatFormat::Unknown);
  REQUIRE_FALSE(error.empty());
}

TEST_CASE("parsers reject unterminated input") {
  dater::Dat dat;
  std::string error;
  REQUIRE_FALSE(dater::parse_logiqx_string("<datafile><game name=\"x\">", dat, error));
  REQUIRE_FALSE(error.empty());

  error.clear();
  REQUIRE_FALSE(dater::parse_clrmamepro_string("game ( name \"x\"", dat, error));
  REQUIRE_FALSE(error.empty());
}

TEST_CASE("checksum normalisation rejects malformed values") {
  REQUIRE(dater::normalize_crc("ABC") == "00000abc");
  REQUIRE(dater::normalize_crc("0x12345678") == "12345678");
  REQUIRE(dater::normalize_crc("xyz").empty());
  REQUIRE(dater::normalize_crc("123456789").empty());
  REQUIRE(dater::normalize_md5("D41D8CD98F00B204E9800998ECF8427E") ==
          "d41d8cd98f00b204e9800998ecf8427e");
  REQUIRE(dater::normalize_md5("short").empty());
  REQUIRE(dater::normalize_sha1("A9993E364706816ABA3E25717850C26C9CD0D89D") ==
          "a9993e364706816aba3e25717850c26c9cd0d89d");
}
