#include "catch.hpp"

#include <cstdint>
#include <string>
#include <vector>

#include "auditor.h"
#include "dedup.h"
#include "disc/gamecube.h"
#include "nlohmann/json.hpp"
#include "test_util.h"

namespace {

const dater::GameResult* find_game(const dater::AuditReport& report,
                                   const std::string& name) {
  for (const auto& game : report.games) {
    if (game.game.name == name) return &game;
  }
  return nullptr;
}

const dater::ContentUnit* find_disc_unit(const dater::AuditReport& report) {
  for (const auto& unit : report.units) {
    if (unit.is_disc()) return &unit;
  }
  return nullptr;
}

}  // namespace

TEST_CASE("GameCube boot header and FST list synthetic fixture files") {
  const std::string image = test_util::fixture_dir() + "/gamecube/synthetic.gc.iso";
  std::string error;
  REQUIRE(dater::is_gamecube_iso(image, error));

  dater::GameCubeInfo info;
  REQUIRE(dater::read_gamecube(image, info, error));
  REQUIRE(info.header.game_code == "GTST");
  REQUIRE(info.header.maker_code == "01");
  REQUIRE(info.header.disc_number == 0);
  REQUIRE(info.header.version == 1);
  REQUIRE(info.header.magic == dater::kGameCubeMagic);
  REQUIRE(info.header.title == "Synthetic GameCube");
  REQUIRE(info.header.fst_offset == 0x800);
  REQUIRE(info.header.fst_size == 0x100);

  REQUIRE(info.files.size() == 3);
  REQUIRE(info.files[0].path == "dir/data.bin");
  REQUIRE(info.files[0].offset == 0x1100);
  REQUIRE(info.files[0].size == 0x40);
  REQUIRE(info.files[1].path == "dir/empty.bin");
  REQUIRE(info.files[1].size == 0);
  REQUIRE(info.files[2].path == "readme.txt");
  REQUIRE(info.files[2].offset == 0x1000);
  REQUIRE(info.files[2].size == 0x20);
}

TEST_CASE("GameCube block splitting is deterministic and summarizes duplicates") {
  const std::string image = test_util::fixture_dir() + "/gamecube/synthetic.gc.iso";
  std::string error;

  dater::BlockedUnit first;
  dater::BlockedUnit second;
  REQUIRE(dater::populate_gamecube_blocks(image, 0x8000, first, error));
  REQUIRE(dater::populate_gamecube_blocks(image, 0x8000, second, error));
  REQUIRE(first.kind() == dater::ContentKind::Blocked);
  REQUIRE(first.is_disc());
  REQUIRE(first.block_size == 0x8000);
  REQUIRE(first.stride == 0);
  REQUIRE(first.total_size == 0x20000);
  REQUIRE(first.blocks.size() == 4);
  REQUIRE(second.blocks.size() == first.blocks.size());

  for (size_t i = 0; i < first.blocks.size(); ++i) {
    REQUIRE(first.blocks[i].offset == i * 0x8000);
    REQUIRE(first.blocks[i].size == 0x8000);
    REQUIRE(first.blocks[i].crc == second.blocks[i].crc);
    REQUIRE(first.blocks[i].sha1 == second.blocks[i].sha1);
  }
  REQUIRE(first.blocks[1].sha1 == first.blocks[2].sha1);
  REQUIRE(first.blocks[1].sha1 == first.blocks[3].sha1);
  REQUIRE(first.blocks[0].sha1 != first.blocks[1].sha1);

  const dater::BlockSummary summary = dater::summarize_blocks(first);
  REQUIRE(summary.count == 4);
  REQUIRE(summary.total_size == 0x20000);
  REQUIRE(summary.unique_blocks == 2);
  REQUIRE(summary.unique_bytes == 0x10000);
  REQUIRE(summary.duplicate_blocks == 2);
  REQUIRE(summary.dedup_potential_bytes == 0x10000);
}

TEST_CASE("GameCube is audited by whole-image hash and reported as read-only") {
  const std::string dat = test_util::fixture_dir() + "/gamecube.dat";
  const std::string folder = test_util::fixture_dir() + "/gamecube";
  dater::AuditOptions options;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat, folder, options, report, error));

  const dater::GameResult* game = find_game(report, "Synthetic GameCube");
  REQUIRE(game != nullptr);
  REQUIRE(game->status == dater::SetStatus::Correct);
  REQUIRE(report.disc_paths.size() == 1);
  REQUIRE(report.disc_paths[0] == "synthetic.gc.iso");
  REQUIRE(report.gamecube.size() == 1);
  REQUIRE(report.gamecube[0].relative == "synthetic.gc.iso");
  REQUIRE(report.gamecube[0].files.size() == 3);
  REQUIRE(report.gamecube[0].block_summary.count == 4);
  REQUIRE(report.gamecube[0].block_summary.dedup_potential_bytes == 0x10000);

  const dater::ContentUnit* disc = find_disc_unit(report);
  REQUIRE(disc != nullptr);
  dater::EntryRef ref{0, 0};
  std::string path;
  bool in_zip = false;
  REQUIRE_FALSE(dater::entry_path(report.units, ref, path, in_zip));

  using nlohmann::json;
  const json root = json::parse(dater::render_json(report));
  REQUIRE(root["stats"]["correct"] == 1);
  REQUIRE(root["discs"]["detected"] == 1);
  REQUIRE(root["discs"]["supported"] == false);
  REQUIRE(root["discs"]["paths"][0] == "synthetic.gc.iso");
  REQUIRE(root["discs"]["gamecube"].size() == 1);
  const json& gc = root["discs"]["gamecube"][0];
  REQUIRE(gc["read_only"] == true);
  REQUIRE(gc["game_code"] == "GTST");
  REQUIRE(gc["title"] == "Synthetic GameCube");
  REQUIRE(gc["files"].size() == 3);
  REQUIRE(gc["blocks"]["count"] == 4);
  REQUIRE(gc["blocks"]["dedup_potential_bytes"] == 0x10000);

  const std::string text = dater::render_text(report);
  REQUIRE(text.find("gamecube (read-only): synthetic.gc.iso") !=
          std::string::npos);
}

TEST_CASE("GameCube images are excluded from rename and fix actions") {
  const std::string dat_text =
      R"(<?xml version="1.0"?>
<datafile>
  <header><name>Renamed GameCube</name></header>
  <game name="Renamed GameCube">
    <rom name="different.gc.iso" size="131072" crc="404001bc"
         sha1="0dd16336ef99c98505459b916d912cdc0bdc0411"/>
  </game>
</datafile>
)";
  test_util::TempDir temp("gamecube_fix");
  const std::string dat = (temp.path() / "misnamed.dat").string();
  test_util::write_text(temp.path() / "misnamed.dat", dat_text);

  dater::AuditOptions options;
  dater::AuditReport report;
  std::string error;
  REQUIRE(dater::audit(dat, test_util::fixture_dir() + "/gamecube", options,
                       report, error));
  const dater::GameResult* game = find_game(report, "Renamed GameCube");
  REQUIRE(game != nullptr);
  REQUIRE(game->status == dater::SetStatus::Misnamed);

  std::vector<std::string> log;
  std::string rename_error;
  REQUIRE(dater::rename_misnamed(report, false, log, rename_error));
  REQUIRE(rename_error.empty());
  REQUIRE(log.size() == 1);
  REQUIRE(log[0].find("disc image is read-only") != std::string::npos);

  dater::FixResult plan = dater::plan_fixes(report, false, false, true);
  for (const auto& action : plan.actions) {
    REQUIRE(action.target.find(".iso") == std::string::npos);
    REQUIRE(action.source.find(".iso") == std::string::npos);
  }
}
