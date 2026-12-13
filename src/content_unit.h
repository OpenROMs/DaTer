#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "model.h"

namespace dater {

enum class ContentKind { WholeFile, Blocked };

// Thin wrapper around the existing whole-file/zip-entry Unit. It deliberately
// delegates every field so current auditing and dedup behavior is unchanged.
struct WholeFileUnit {
  Unit data;

  ContentKind kind() const { return ContentKind::WholeFile; }
  const std::string& path() const { return data.path; }
  const std::string& relative() const { return data.relative; }
  const std::string& set_name() const { return data.set_name; }
  const std::string& error() const { return data.error; }
  bool is_zip() const { return data.is_zip; }
  bool is_dir_group() const { return data.is_dir_group; }
  bool is_disc() const { return data.is_disc; }
  const std::vector<Entry>& entries() const { return data.entries; }
};

// One fixed-size block in a future disc-image unit. Blocks are content-
// addressed with the existing CRC32+size+SHA1 tuple. Reusing that tuple avoids
// a new hash dependency; a faster non-cryptographic hash can be added later
// without changing this data model.
struct ContentBlock {
  uint64_t offset = 0;
  uint64_t size = 0;
  uint32_t crc = 0;
  std::string sha1;
};

// Data model only. No scanner, splitter or reader is implemented in Phase 3.
// `stride` and `payload_offset` leave room for formats that interleave
// per-sector hashes or padding with payload, without adding that logic yet.
class BlockedUnit {
 public:
  ContentKind kind() const { return ContentKind::Blocked; }
  const std::string& path() const { return path_; }
  std::string& path() { return path_; }
  const std::string& relative() const { return relative_; }
  std::string& relative() { return relative_; }
  const std::string& set_name() const { return set_name_; }
  std::string& set_name() { return set_name_; }
  const std::string& error() const { return error_; }
  std::string& error() { return error_; }
  bool is_zip() const { return false; }
  bool is_dir_group() const { return false; }
  bool is_disc() const { return true; }
  const std::vector<Entry>& entries() const { return empty_entries(); }

  uint64_t block_size = 0;
  uint64_t stride = 0;          // 0 = blocks are tightly packed
  uint64_t payload_offset = 0;  // skip interleaved metadata at the start
  uint64_t total_size = 0;
  std::vector<ContentBlock> blocks;

 private:
  static const std::vector<Entry>& empty_entries() {
    static const std::vector<Entry> empty;
    return empty;
  }

  std::string path_;
  std::string relative_;
  std::string set_name_;
  std::string error_;
};

// Copyable discriminated union used by the auditor and dedup engine. A later
// BlockedUnit implementation can be stored here without changing callers that
// consume path()/entries()/error()/kind().
class ContentUnit {
 public:
  ContentUnit() : value_(WholeFileUnit{}) {}
  ContentUnit(Unit unit) : value_(WholeFileUnit{std::move(unit)}) {}
  ContentUnit(WholeFileUnit unit) : value_(std::move(unit)) {}
  ContentUnit(BlockedUnit unit) : value_(std::move(unit)) {}

  ContentKind kind() const {
    return std::visit([](const auto& unit) { return unit.kind(); }, value_);
  }
  bool is_whole_file() const {
    return std::holds_alternative<WholeFileUnit>(value_);
  }
  bool is_blocked() const { return std::holds_alternative<BlockedUnit>(value_); }

  const Unit* as_whole_file() const {
    const auto* whole = std::get_if<WholeFileUnit>(&value_);
    return whole == nullptr ? nullptr : &whole->data;
  }
  Unit* as_whole_file() {
    auto* whole = std::get_if<WholeFileUnit>(&value_);
    return whole == nullptr ? nullptr : &whole->data;
  }
  const BlockedUnit* as_blocked() const {
    return std::get_if<BlockedUnit>(&value_);
  }
  BlockedUnit* as_blocked() { return std::get_if<BlockedUnit>(&value_); }

  const std::string& path() const {
    return std::visit([](const auto& unit) -> const std::string& {
      return unit.path();
    }, value_);
  }
  const std::string& relative() const {
    return std::visit([](const auto& unit) -> const std::string& {
      return unit.relative();
    }, value_);
  }
  const std::string& set_name() const {
    return std::visit([](const auto& unit) -> const std::string& {
      return unit.set_name();
    }, value_);
  }
  const std::string& error() const {
    return std::visit([](const auto& unit) -> const std::string& {
      return unit.error();
    }, value_);
  }
  bool is_zip() const {
    return std::visit([](const auto& unit) { return unit.is_zip(); }, value_);
  }
  bool is_dir_group() const {
    return std::visit([](const auto& unit) { return unit.is_dir_group(); },
                      value_);
  }
  bool is_disc() const {
    return std::visit([](const auto& unit) { return unit.is_disc(); }, value_);
  }
  const std::vector<Entry>& entries() const {
    return std::visit([](const auto& unit) -> const std::vector<Entry>& {
      return unit.entries();
    }, value_);
  }

 private:
  std::variant<WholeFileUnit, BlockedUnit> value_;
};

}  // namespace dater
