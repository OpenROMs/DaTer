#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "auditor.h"
#include "catch.hpp"
#include "dedup.h"
#include "hash.h"
#include "test_util.h"
#include "zip.h"

namespace {

namespace fs = std::filesystem;

dater::Entry entry_for(const std::string& text, const std::string& name) {
  dater::FileHashes hashes;
  dater::hash_bytes_ex(reinterpret_cast<const uint8_t*>(text.data()),
                       text.size(), true, true, false, hashes);
  dater::Entry entry;
  entry.name = name;
  entry.size = hashes.size;
  entry.crc = hashes.crc;
  entry.md5 = hashes.md5;
  entry.sha1 = hashes.sha1;
  return entry;
}

dater::Rom rom_for(const std::string& text, const std::string& name) {
  dater::FileHashes hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                    true, true, hashes);
  dater::Rom rom;
  rom.name = name;
  rom.size = hashes.size;
  rom.has_size = true;
  rom.crc = dater::crc32_hex(hashes.crc);
  rom.md5 = hashes.md5;
  rom.sha1 = hashes.sha1;
  return rom;
}

std::vector<uint8_t> bytes_with(const std::string& prefix, size_t total) {
  std::vector<uint8_t> data(total, 0);
  for (size_t i = 0; i < prefix.size() && i < total; ++i) {
    data[i] = static_cast<uint8_t>(prefix[i]);
  }
  return data;
}

}  // namespace

TEST_CASE("console header detection covers the supported formats") {
  REQUIRE(dater::detect_header(bytes_with("NES\x1A", 16).data(), 16).type ==
          dater::HeaderType::NES);
  REQUIRE(dater::detect_header(bytes_with("FDS\x1A", 16).data(), 16).type ==
          dater::HeaderType::FDS);
  REQUIRE(dater::detect_header(bytes_with("LYNX", 64).data(), 64).type ==
          dater::HeaderType::Lynx);

  auto snes = bytes_with("", 512);
  snes[22] = 0xAA;
  snes[23] = 0xBB;
  snes[24] = 0x04;
  REQUIRE(dater::detect_header(snes.data(), snes.size()).type ==
          dater::HeaderType::SNES);
  REQUIRE(dater::detect_header(snes.data(), snes.size()).length == 512);

  auto a7800 = bytes_with("", 128);
  const std::string magic = "ATARI7800";
  for (size_t i = 0; i < magic.size(); ++i) {
    a7800[1 + i] = static_cast<uint8_t>(magic[i]);
  }
  REQUIRE(dater::detect_header(a7800.data(), a7800.size()).type ==
          dater::HeaderType::A7800);

  auto pce = bytes_with("", 512);
  const uint8_t pce_magic[] = {0x40, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0xAA, 0xBB, 0x02};
  for (size_t i = 0; i < sizeof(pce_magic); ++i) pce[i] = pce_magic[i];
  REQUIRE(dater::detect_header(pce.data(), pce.size()).type ==
          dater::HeaderType::PCE);

  auto psid = bytes_with("PSID", 118);
  psid[6] = 0x00;
  psid[7] = 0x76;
  const auto psid_info = dater::detect_header(psid.data(), psid.size());
  REQUIRE(psid_info.type == dater::HeaderType::PSID);
  REQUIRE(psid_info.length == 118);

  REQUIRE(dater::detect_header(bytes_with("SNES-SPC", 256).data(), 256).type ==
          dater::HeaderType::SPC);
  REQUIRE(dater::detect_header(nullptr, 0).type == dater::HeaderType::None);
}

TEST_CASE("StreamHasher computes the payload hashes after a NES header") {
  std::string header(16, '\0');
  header[0] = 'N';
  header[1] = 'E';
  header[2] = 'S';
  header[3] = '\x1A';
  const std::string payload = "payload-data-123";
  const std::string file = header + payload;

  dater::FileHashes full;
  dater::hash_bytes_ex(reinterpret_cast<const uint8_t*>(file.data()),
                       file.size(), true, true, true, full);
  dater::FileHashes payload_hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(payload.data()),
                    payload.size(), true, true, payload_hashes);

  REQUIRE(full.has_alt);
  REQUIRE(full.header_type == dater::HeaderType::NES);
  REQUIRE(full.header_len == 16);
  REQUIRE(full.alt_size == payload.size());
  REQUIRE(full.alt_crc == payload_hashes.crc);
  REQUIRE(full.alt_md5 == payload_hashes.md5);
  REQUIRE(full.alt_sha1 == payload_hashes.sha1);
  REQUIRE(full.crc != payload_hashes.crc);
}

TEST_CASE("content groups split CRC collisions by strong hashes") {
  const std::string a = "same-crc-content-a";
  const std::string b = "same-crc-content-b";
  dater::Entry entry_a = entry_for(a, "a.bin");
  dater::Entry entry_b = entry_for(b, "b.bin");
  dater::Entry entry_c = entry_for(a, "c.bin");

  // Force a CRC collision: A and B share the CRC bucket but differ by SHA1.
  entry_b.crc = entry_a.crc;
  entry_b.sha1 = "0000000000000000000000000000000000000000";
  entry_b.md5 = "00000000000000000000000000000000";

  dater::Unit unit;
  unit.path = "/tmp/dedup-unit";
  unit.is_dir_group = true;
  unit.set_name = "unit";
  unit.entries = {entry_a, entry_b, entry_c};

  dater::Dat dat;
  dater::Game game;
  game.name = "Game";
  dater::Rom rom = rom_for(a, "a.bin");
  game.roms.push_back(rom);
  dat.games.push_back(game);

  const auto groups = dater::build_groups({unit}, dat);
  REQUIRE(groups.size() == 2);
  REQUIRE(groups[0].entries.size() == 2);
  REQUIRE(groups[1].entries.size() == 1);
  REQUIRE(groups[0].roms.size() == 1);
  REQUIRE(groups[1].roms.empty());
}

TEST_CASE("incomplete DAT tuples join a group discovered from files") {
  const std::string text = "shared-content";
  dater::Entry entry = entry_for(text, "shared.bin");
  dater::Unit unit;
  unit.path = "/tmp/dedup-unit";
  unit.is_dir_group = true;
  unit.set_name = "unit";
  unit.entries = {entry};

  dater::Dat dat;
  dater::Game game;
  game.name = "Game";
  dater::Rom rom;
  rom.name = "shared.bin";
  rom.sha1 = entry.sha1;  // SHA1 only: no CRC and no size in the DAT.
  game.roms.push_back(rom);
  dat.games.push_back(game);

  const auto groups = dater::build_groups({unit}, dat);
  REQUIRE(groups.size() == 1);
  REQUIRE(groups[0].entries.size() == 1);
  REQUIRE(groups[0].roms.size() == 1);
}

TEST_CASE("alternate-header groups match payload-only DAT entries") {
  std::string header(16, '\0');
  header[0] = 'N';
  header[1] = 'E';
  header[2] = 'S';
  header[3] = '\x1A';
  const std::string payload = "payload-data-123";
  const std::string file = header + payload;

  dater::FileHashes full;
  dater::hash_bytes_ex(reinterpret_cast<const uint8_t*>(file.data()),
                       file.size(), true, true, true, full);
  dater::FileHashes payload_hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(payload.data()),
                    payload.size(), true, true, payload_hashes);

  dater::Entry entry;
  entry.name = "nesgame.nes";
  entry.size = full.size;
  entry.crc = full.crc;
  entry.md5 = full.md5;
  entry.sha1 = full.sha1;
  entry.header_type = full.header_type;
  entry.header_len = full.header_len;
  entry.has_alt = full.has_alt;
  entry.alt_size = full.alt_size;
  entry.alt_crc = full.alt_crc;
  entry.alt_md5 = full.alt_md5;
  entry.alt_sha1 = full.alt_sha1;

  dater::Unit unit;
  unit.path = "/tmp/dedup-unit";
  unit.is_dir_group = true;
  unit.set_name = "NesGame";
  unit.entries = {entry};

  dater::Dat dat;
  dater::Game game;
  game.name = "NesGame";
  dater::Rom rom;
  rom.name = "nesgame.nes";
  rom.size = payload_hashes.size;
  rom.has_size = true;
  rom.crc = dater::crc32_hex(payload_hashes.crc);
  rom.md5 = payload_hashes.md5;
  rom.sha1 = payload_hashes.sha1;
  game.roms.push_back(rom);
  dat.games.push_back(game);

  const auto groups = dater::build_groups({unit}, dat);
  REQUIRE(groups.size() == 1);
  REQUIRE(groups[0].entries.size() == 1);
  REQUIRE(groups[0].roms.size() == 1);
  REQUIRE(groups[0].has_alt);
  REQUIRE(groups[0].alt_key.crc == rom.crc);
}

TEST_CASE("fixable is true when a missing game exists in another content group") {
  const std::string text = "shared-content";
  dater::Entry entry = entry_for(text, "shared.bin");
  dater::Unit unit;
  unit.path = "/tmp/dedup-unit";
  unit.is_dir_group = true;
  unit.set_name = "Somewhere";
  unit.entries = {entry};

  dater::Dat dat;
  dater::Game game;
  game.name = "MissingGame";
  game.roms.push_back(rom_for(text, "shared.bin"));
  dat.games.push_back(game);

  dater::AuditReport report;
  report.dat = dat;
  report.units = {unit};
  dater::GameResult result;
  result.game = game;
  result.status = dater::SetStatus::Missing;
  report.games.push_back(result);

  const auto groups = dater::build_groups(report.units, report.dat);
  dater::compute_dedup(report, groups);
  REQUIRE(report.games[0].fixable);
  REQUIRE(report.dedup.fixable_games == 1);
}

TEST_CASE("ZIP entries carry alternate payload hashes") {
  test_util::TempDir dir("zip_alt");
  std::string header(16, '\0');
  header[0] = 'N';
  header[1] = 'E';
  header[2] = 'S';
  header[3] = '\x1A';
  const std::string payload = "zip-payload-data";
  const std::string file = header + payload;
  const fs::path zip_path = dir.path() / "NesZip.zip";
  REQUIRE(test_util::make_zip(zip_path, {{"nesgame.nes", file}}));

  std::vector<dater::ZipEntryMeta> entries;
  std::string error;
  REQUIRE(dater::zip_list_meta(zip_path.string(), entries, error));
  REQUIRE(entries.size() == 1);
  REQUIRE(dater::zip_hash_entries(zip_path.string(), entries, true, true, error,
                                  true));
  dater::FileHashes payload_hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(payload.data()),
                    payload.size(), true, true, payload_hashes);
  REQUIRE(entries[0].has_alt);
  REQUIRE(entries[0].header_type == dater::HeaderType::NES);
  REQUIRE(entries[0].alt_size == payload.size());
  REQUIRE(entries[0].alt_crc == payload_hashes.crc);
  REQUIRE(entries[0].alt_sha1 == payload_hashes.sha1);
}

TEST_CASE("audit matches a headered ZIP entry via its payload hashes") {
  test_util::TempDir dir("zip_alt_audit");
  const fs::path root = dir.path() / "roms";
  fs::create_directories(root);

  std::string header(16, '\0');
  header[0] = 'N';
  header[1] = 'E';
  header[2] = 'S';
  header[3] = '\x1A';
  const std::string payload = "zip-payload-data";
  REQUIRE(test_util::make_zip(root / "NesZip.zip", {{"nesgame.nes", header + payload}}));

  dater::FileHashes payload_hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(payload.data()),
                    payload.size(), true, true, payload_hashes);
  const std::string dat =
      "<?xml version=\"1.0\"?>\n<datafile>\n  <header><name>AltZip</name></header>\n"
      "  <game name=\"NesZip\">\n    <rom name=\"nesgame.nes\" size=\"" +
      std::to_string(payload.size()) + "\" crc=\"" +
      dater::crc32_hex(payload_hashes.crc) + "\" sha1=\"" +
      payload_hashes.sha1 + "\"/>\n  </game>\n</datafile>\n";
  const fs::path dat_path = dir.path() / "alt.zip.dat";
  test_util::write_text(dat_path, dat);

  dater::AuditOptions options;
  options.dedup = true;
  options.threads = 1;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat_path.string(), root.string(), options, report, error));
  REQUIRE(report.correct == 1);
  REQUIRE(report.games[0].roms.size() == 1);
  REQUIRE(report.games[0].roms[0].found);
  REQUIRE(report.games[0].roms[0].via_alt);
}

TEST_CASE("misnamed games are renamed, not counted as content-fixable") {
  const std::string text = "shared-content";
  dater::Entry entry = entry_for(text, "shared.bin");
  dater::Unit unit;
  unit.path = "/tmp/dedup-unit";
  unit.is_dir_group = true;
  unit.set_name = "WrongName";
  unit.entries = {entry};

  dater::Dat dat;
  dater::Game game;
  game.name = "RightName";
  game.roms.push_back(rom_for(text, "shared.bin"));
  dat.games.push_back(game);

  dater::AuditReport report;
  report.dat = dat;
  report.units = {unit};
  dater::GameResult result;
  result.game = game;
  result.status = dater::SetStatus::Misnamed;
  report.games.push_back(result);

  const auto groups = dater::build_groups(report.units, report.dat);
  dater::compute_dedup(report, groups);
  REQUIRE_FALSE(report.games[0].fixable);
  REQUIRE(report.dedup.fixable_games == 0);
}
