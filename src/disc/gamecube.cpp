#include "disc/gamecube.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "common.h"
#include "hash.h"

namespace dater {
namespace {

namespace fs = std::filesystem;

uint32_t read_be32(const uint8_t* data) {
  return (static_cast<uint32_t>(data[0]) << 24) |
         (static_cast<uint32_t>(data[1]) << 16) |
         (static_cast<uint32_t>(data[2]) << 8) |
         static_cast<uint32_t>(data[3]);
}

std::string fixed_string(const uint8_t* data, size_t length) {
  std::string value(reinterpret_cast<const char*>(data), length);
  const size_t nul = value.find('\0');
  if (nul != std::string::npos) value.resize(nul);
  while (!value.empty() &&
         (value.back() == ' ' || value.back() == '\0')) {
    value.pop_back();
  }
  return value;
}

bool read_file_size(std::ifstream& in, uint64_t& size) {
  in.seekg(0, std::ios::end);
  const std::streamoff end = in.tellg();
  if (end < 0) return false;
  size = static_cast<uint64_t>(end);
  in.seekg(0, std::ios::beg);
  return true;
}

bool parse_fst(const std::vector<uint8_t>& fst, uint64_t image_size,
               std::vector<GameCubeFile>& files, std::string& error) {
  if (fst.size() < 12) {
    error = "GameCube FST is too small";
    return false;
  }
  const uint32_t entry_count = read_be32(fst.data() + 8);
  if (entry_count == 0 ||
      static_cast<uint64_t>(entry_count) * 12 > fst.size()) {
    error = "GameCube FST entry count is invalid";
    return false;
  }
  const uint32_t root_name = read_be32(fst.data());
  if ((root_name & 0xFF000000u) == 0) {
    error = "GameCube FST root is not a directory";
    return false;
  }
  const size_t string_table = static_cast<size_t>(entry_count) * 12;

  auto name_for = [&](uint32_t index, std::string& name) -> bool {
    const size_t entry_offset = static_cast<size_t>(index) * 12;
    if (entry_offset + 12 > fst.size()) {
      error = "GameCube FST entry is out of range";
      return false;
    }
    const uint32_t raw = read_be32(fst.data() + entry_offset);
    const size_t name_offset = string_table + (raw & 0xFFFFFFu);
    if (name_offset >= fst.size()) {
      error = "GameCube FST name offset is out of range";
      return false;
    }
    const char* begin = reinterpret_cast<const char*>(fst.data() + name_offset);
    const char* end = static_cast<const char*>(
        std::memchr(begin, '\0', fst.size() - name_offset));
    if (end == nullptr) {
      error = "GameCube FST name is not terminated";
      return false;
    }
    name.assign(begin, static_cast<size_t>(end - begin));
    if (name.empty()) {
      error = "GameCube FST entry has an empty name";
      return false;
    }
    return true;
  };

  std::function<bool(uint32_t, const std::string&)> walk =
      [&](uint32_t index, const std::string& prefix) -> bool {
    const size_t entry_offset = static_cast<size_t>(index) * 12;
    if (entry_offset + 12 > fst.size()) {
      error = "GameCube FST directory is out of range";
      return false;
    }
    const uint32_t end = read_be32(fst.data() + entry_offset + 8);
    if (end > entry_count || end <= index) {
      error = "GameCube FST directory range is invalid";
      return false;
    }
    uint32_t child = index + 1;
    while (child < end) {
      const size_t child_offset = static_cast<size_t>(child) * 12;
      if (child_offset + 12 > fst.size()) {
        error = "GameCube FST child is out of range";
        return false;
      }
      const uint32_t raw = read_be32(fst.data() + child_offset);
      const bool is_dir = (raw & 0xFF000000u) != 0;
      std::string name;
      if (!name_for(child, name)) return false;
      if (is_dir) {
        const uint32_t sub_end =
            read_be32(fst.data() + child_offset + 8);
        if (sub_end <= child || sub_end > end) {
          error = "GameCube FST subdirectory range is invalid";
          return false;
        }
        if (!walk(child, prefix + name + "/")) return false;
        child = sub_end;
      } else {
        const uint32_t offset = read_be32(fst.data() + child_offset + 4);
        const uint32_t size = read_be32(fst.data() + child_offset + 8);
        if (size > 0 &&
            static_cast<uint64_t>(offset) + size > image_size) {
          error = "GameCube FST file range is outside the image";
          return false;
        }
        files.push_back({prefix + name, offset, size});
        ++child;
      }
    }
    return true;
  };

  return walk(0, "");
}

}  // namespace

bool is_gamecube_iso(const std::string& path, std::string& error) {
  error.clear();
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "Cannot open disc image: " + path;
    return false;
  }
  uint8_t header[0x20]{};
  in.read(reinterpret_cast<char*>(header), sizeof(header));
  if (in.gcount() != static_cast<std::streamsize>(sizeof(header))) {
    return false;
  }
  return read_be32(header + 0x1C) == kGameCubeMagic;
}

bool read_gamecube(const std::string& path, GameCubeInfo& info,
                   std::string& error) {
  error.clear();
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "Cannot open disc image: " + path;
    return false;
  }
  uint64_t image_size = 0;
  if (!read_file_size(in, image_size) || image_size < 0x440) {
    error = "Disc image is too small for a GameCube header";
    return false;
  }

  uint8_t header[0x440]{};
  in.read(reinterpret_cast<char*>(header), sizeof(header));
  if (in.gcount() != static_cast<std::streamsize>(sizeof(header))) {
    error = "Cannot read GameCube header";
    return false;
  }
  const uint32_t magic = read_be32(header + 0x1C);
  if (magic != kGameCubeMagic) {
    error = "Not a GameCube image (magic mismatch)";
    return false;
  }

  GameCubeInfo parsed;
  parsed.path = path;
  parsed.header.game_code = fixed_string(header, 4);
  parsed.header.maker_code = fixed_string(header + 4, 2);
  parsed.header.disc_number = header[6];
  parsed.header.version = header[7];
  parsed.header.magic = magic;
  parsed.header.title = fixed_string(header + 0x20, 0x3E0);
  parsed.header.dol_offset = read_be32(header + 0x420);
  parsed.header.fst_offset = read_be32(header + 0x424);
  parsed.header.fst_size = read_be32(header + 0x428);
  parsed.header.fst_max_size = read_be32(header + 0x42C);

  if (parsed.header.fst_size < 12 ||
      parsed.header.fst_size > 128u * 1024u * 1024u ||
      static_cast<uint64_t>(parsed.header.fst_offset) +
              parsed.header.fst_size >
          image_size) {
    error = "GameCube FST range is invalid";
    return false;
  }

  std::vector<uint8_t> fst(parsed.header.fst_size);
  in.seekg(parsed.header.fst_offset, std::ios::beg);
  in.read(reinterpret_cast<char*>(fst.data()),
          static_cast<std::streamsize>(fst.size()));
  if (in.gcount() != static_cast<std::streamsize>(fst.size())) {
    error = "Cannot read GameCube FST";
    return false;
  }
  if (fst.back() != 0) {
    error = "GameCube FST is not null-terminated";
    return false;
  }
  if (!parse_fst(fst, image_size, parsed.files, error)) return false;
  std::sort(parsed.files.begin(), parsed.files.end(),
            [](const GameCubeFile& a, const GameCubeFile& b) {
              return a.path < b.path;
            });
  info = std::move(parsed);
  return true;
}

bool populate_gamecube_blocks(const std::string& path, uint64_t block_size,
                              BlockedUnit& unit, std::string& error) {
  error.clear();
  if (block_size == 0) {
    error = "GameCube block size must be non-zero";
    return false;
  }
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "Cannot open disc image: " + path;
    return false;
  }
  uint64_t image_size = 0;
  if (!read_file_size(in, image_size)) {
    error = "Cannot determine disc image size";
    return false;
  }

  unit = BlockedUnit{};
  unit.path() = path;
  unit.set_name() = to_utf8(from_utf8(path).stem());
  unit.block_size = block_size;
  unit.stride = 0;
  unit.payload_offset = 0;
  unit.total_size = image_size;

  const uint64_t buffer_size = std::min<uint64_t>(block_size, image_size);
  if (buffer_size == 0) return true;
  std::vector<uint8_t> buffer(static_cast<size_t>(buffer_size));
  uint64_t offset = 0;
  while (offset < image_size) {
    const uint64_t size = std::min<uint64_t>(block_size, image_size - offset);
    in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    in.read(reinterpret_cast<char*>(buffer.data()),
            static_cast<std::streamsize>(size));
    if (in.gcount() != static_cast<std::streamsize>(size)) {
      error = "Cannot read GameCube block";
      return false;
    }
    FileHashes hashes;
    hash_bytes(buffer.data(), static_cast<size_t>(size), false, true, hashes);
    ContentBlock block;
    block.offset = offset;
    block.size = size;
    block.crc = hashes.crc;
    block.sha1 = hashes.sha1;
    unit.blocks.push_back(std::move(block));
    offset += size;
  }
  return true;
}

BlockSummary summarize_blocks(const BlockedUnit& unit) {
  BlockSummary summary;
  std::unordered_set<std::string> unique;
  for (const ContentBlock& block : unit.blocks) {
    ++summary.count;
    summary.total_size += block.size;
    const std::string key =
        (block.sha1.empty() ? std::to_string(block.crc) : block.sha1) + ":" +
        std::to_string(block.size) + ":" + std::to_string(block.crc);
    if (unique.insert(key).second) {
      ++summary.unique_blocks;
      summary.unique_bytes += block.size;
    } else {
      ++summary.duplicate_blocks;
    }
  }
  summary.dedup_potential_bytes = summary.total_size - summary.unique_bytes;
  return summary;
}

}  // namespace dater
