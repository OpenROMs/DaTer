#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../content_unit.h"

namespace dater {

constexpr uint32_t kGameCubeMagic = 0xC2339F3Du;
constexpr uint64_t kDefaultGameCubeBlockSize = 32 * 1024;

struct GameCubeHeader {
  std::string game_code;
  std::string maker_code;
  uint8_t disc_number = 0;
  uint8_t version = 0;
  uint32_t magic = 0;
  std::string title;
  uint32_t dol_offset = 0;
  uint32_t fst_offset = 0;
  uint32_t fst_size = 0;
  uint32_t fst_max_size = 0;
};

struct GameCubeFile {
  std::string path;  // relative to the image root
  uint32_t offset = 0;
  uint32_t size = 0;
};

struct BlockSummary {
  uint64_t count = 0;
  uint64_t total_size = 0;
  uint64_t unique_blocks = 0;
  uint64_t unique_bytes = 0;
  uint64_t duplicate_blocks = 0;
  uint64_t dedup_potential_bytes = 0;
};

struct GameCubeInfo {
  std::string path;
  std::string relative;
  GameCubeHeader header;
  std::vector<GameCubeFile> files;
  BlockedUnit blocks;
  BlockSummary block_summary;
  std::string error;
};

// Reads only the 0x20-byte boot area needed to identify a GameCube image.
bool is_gamecube_iso(const std::string& path, std::string& error);

// Metadata-only reader: boot.bin header plus the FST file list. No block
// splitting or write path is performed here.
bool read_gamecube(const std::string& path, GameCubeInfo& info,
                   std::string& error);

// Populates a BlockedUnit with fixed-size CRC32+SHA1 blocks over the image
// data region. GameCube has no Wii-style stride/interleaved hash layer.
bool populate_gamecube_blocks(const std::string& path, uint64_t block_size,
                              BlockedUnit& unit, std::string& error);

BlockSummary summarize_blocks(const BlockedUnit& unit);

}  // namespace dater
