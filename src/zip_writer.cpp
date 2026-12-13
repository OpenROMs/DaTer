#include "zip_writer.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "common.h"
#include "hash.h"
#include "miniz.h"
#include "zip.h"

namespace dater {
namespace {

namespace fs = std::filesystem;

constexpr uint16_t kDosTime = 0xBC00;  // 23:32:00
constexpr uint16_t kDosDate = 0x2198;  // 1996-12-24
constexpr uint16_t kDeflateMethod = 8;
constexpr uint16_t kVersionNeeded = 20;
constexpr uint16_t kFlagMaxCompression = 0x0002;
constexpr uint16_t kFlagUtf8 = 0x0800;

std::string temp_path_for(const std::string& target, const char* suffix) {
  static std::atomic<unsigned> counter{0};
  return target + suffix + std::to_string(counter.fetch_add(1) + 1);
}

std::string normalize_name(std::string name, std::string& error) {
  std::replace(name.begin(), name.end(), '\\', '/');
  if (name.empty()) {
    error = "ZIP entry name is empty";
    return {};
  }
  if (name.front() == '/' || name.back() == '/' ||
      name.find("../") != std::string::npos || name == "..") {
    error = "unsafe ZIP entry name: " + name;
    return {};
  }
  if (name.size() > 0xFFFF) {
    error = "ZIP entry name is too long: " + name;
    return {};
  }
  return name;
}

bool current_offset(std::ostream& out, uint32_t& offset, std::string& error) {
  const std::streamoff position = out.tellp();
  if (position < 0 || static_cast<uint64_t>(position) > 0xFFFFFFFFu) {
    error = "ZIP archive exceeds the 4 GiB non-Zip64 limit";
    return false;
  }
  offset = static_cast<uint32_t>(position);
  return true;
}

bool has_non_ascii(const std::string& value) {
  for (unsigned char c : value) {
    if (c >= 0x80) return true;
  }
  return false;
}

bool write_u16(std::ostream& out, uint16_t value) {
  const char bytes[2] = {static_cast<char>(value & 0xFF),
                         static_cast<char>((value >> 8) & 0xFF)};
  out.write(bytes, sizeof(bytes));
  return static_cast<bool>(out);
}

bool write_u32(std::ostream& out, uint32_t value) {
  const char bytes[4] = {static_cast<char>(value & 0xFF),
                         static_cast<char>((value >> 8) & 0xFF),
                         static_cast<char>((value >> 16) & 0xFF),
                         static_cast<char>((value >> 24) & 0xFF)};
  out.write(bytes, sizeof(bytes));
  return static_cast<bool>(out);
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

struct DeflateFile {
  std::ofstream out;
  tdefl_compressor compressor{};
  Crc32 crc;
  Sha1 sha1;
  uint64_t size = 0;
  bool want_sha1 = false;

  static mz_bool put_buf(const void* buf, int len, void* user) {
    auto* self = static_cast<DeflateFile*>(user);
    if (len < 0) return MZ_FALSE;
    self->out.write(static_cast<const char*>(buf), len);
    return self->out.good() ? MZ_TRUE : MZ_FALSE;
  }

  bool open(const std::string& path, bool want_sha1_in) {
    want_sha1 = want_sha1_in;
    out.open(from_utf8(path), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const int flags =
        static_cast<int>(tdefl_create_comp_flags_from_zip_params(9, -15, 0));
    return tdefl_init(&compressor, put_buf, this, flags) == TDEFL_STATUS_OKAY;
  }

  bool update(const uint8_t* data, size_t length) {
    if (length == 0) return true;
    crc.update(data, length);
    if (want_sha1) sha1.update(data, length);
    size += length;
    const tdefl_status status =
        tdefl_compress_buffer(&compressor, data, length, TDEFL_NO_FLUSH);
    return status == TDEFL_STATUS_OKAY || status == TDEFL_STATUS_DONE;
  }

  bool finish() {
    const tdefl_status status =
        tdefl_compress_buffer(&compressor, nullptr, 0, TDEFL_FINISH);
    out.flush();
    const bool good = out.good();
    out.close();
    return good && (status == TDEFL_STATUS_OKAY || status == TDEFL_STATUS_DONE);
  }
};

bool deflate_loose_file(const std::string& path, bool want_sha1,
                        const std::string& compressed_path, DeflateFile& sink,
                        std::string& error) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "Cannot open source file: " + path;
    return false;
  }
  if (!sink.open(compressed_path, want_sha1)) {
    error = "Cannot create temporary compressed file: " + compressed_path;
    return false;
  }
  std::array<char, 64 * 1024> buffer{};
  while (in) {
    in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const std::streamsize got = in.gcount();
    if (got > 0 &&
        !sink.update(reinterpret_cast<const uint8_t*>(buffer.data()),
                     static_cast<size_t>(got))) {
      error = "Cannot compress source file: " + path;
      return false;
    }
  }
  if (!in.eof()) {
    error = "Cannot read source file: " + path;
    return false;
  }
  if (!sink.finish()) {
    error = "Cannot finish compressed source: " + path;
    return false;
  }
  return true;
}

struct ZipReadContext {
  DeflateFile* sink = nullptr;
  bool ok = true;
};

size_t zip_read_callback(void* opaque, mz_uint64 /*file_ofs*/,
                         const void* buf, size_t n) {
  auto* context = static_cast<ZipReadContext*>(opaque);
  if (!context->sink->update(static_cast<const uint8_t*>(buf), n)) {
    context->ok = false;
    return 0;
  }
  return n;
}

bool deflate_zip_entry(const std::string& zip_path,
                       const std::string& entry_name, bool want_sha1,
                       const std::string& compressed_path, DeflateFile& sink,
                       std::string& error) {
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_file(&archive, zip_path.c_str(), 0)) {
    error = "Cannot open source ZIP: " + zip_path;
    return false;
  }
  const int index = mz_zip_reader_locate_file(
      &archive, entry_name.c_str(), nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE);
  if (index < 0) {
    mz_zip_reader_end(&archive);
    error = "Cannot find ZIP entry \"" + entry_name + "\" in " + zip_path;
    return false;
  }
  mz_zip_archive_file_stat stat{};
  if (!mz_zip_reader_file_stat(&archive, static_cast<mz_uint>(index), &stat) ||
      stat.m_is_directory) {
    mz_zip_reader_end(&archive);
    error = "Not a regular ZIP entry: " + entry_name;
    return false;
  }
  if (!sink.open(compressed_path, want_sha1)) {
    mz_zip_reader_end(&archive);
    error = "Cannot create temporary compressed file: " + compressed_path;
    return false;
  }
  ZipReadContext context{&sink, true};
  if (!mz_zip_reader_extract_to_callback(
          &archive, static_cast<mz_uint>(index), zip_read_callback, &context,
          0) ||
      !context.ok) {
    mz_zip_reader_end(&archive);
    error = "Cannot read ZIP entry \"" + entry_name + "\" from " + zip_path;
    return false;
  }
  mz_zip_reader_end(&archive);
  if (!sink.finish()) {
    error = "Cannot finish compressed entry: " + entry_name;
    return false;
  }
  return true;
}

bool copy_file_bytes(const std::string& source, std::ostream& out,
                     std::string& error) {
  std::ifstream in(from_utf8(source), std::ios::binary);
  if (!in) {
    error = "Cannot reopen compressed data: " + source;
    return false;
  }
  std::array<char, 64 * 1024> buffer{};
  while (in) {
    in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const std::streamsize got = in.gcount();
    if (got > 0) out.write(buffer.data(), got);
  }
  if (!in.eof() || !out) {
    error = "Cannot copy compressed data: " + source;
    return false;
  }
  return true;
}

struct CentralRecord {
  std::string name;
  uint32_t crc = 0;
  uint32_t compressed_size = 0;
  uint32_t uncompressed_size = 0;
  uint32_t local_offset = 0;
  uint16_t flags = 0;
};

std::string central_directory(const std::vector<CentralRecord>& records) {
  std::string out;
  for (const CentralRecord& record : records) {
    append_u32(out, 0x02014b50u);
    append_u16(out, 0);  // version made by
    append_u16(out, kVersionNeeded);
    append_u16(out, record.flags);
    append_u16(out, kDeflateMethod);
    append_u16(out, kDosTime);
    append_u16(out, kDosDate);
    append_u32(out, record.crc);
    append_u32(out, record.compressed_size);
    append_u32(out, record.uncompressed_size);
    append_u16(out, static_cast<uint16_t>(record.name.size()));
    append_u16(out, 0);  // extra field length
    append_u16(out, 0);  // file comment length
    append_u16(out, 0);  // disk number start
    append_u16(out, 0);  // internal file attributes
    append_u32(out, 0);  // external file attributes
    append_u32(out, record.local_offset);
    out.append(record.name);
  }
  return out;
}

}  // namespace

bool zip_write_canonical(const std::string& target,
                         const std::vector<ZipSource>& sources,
                         std::string& error) {
  error.clear();
  std::vector<ZipSource> ordered = sources;
  for (ZipSource& source : ordered) {
    source.name = normalize_name(source.name, error);
    if (!error.empty()) return false;
  }
  std::sort(ordered.begin(), ordered.end(),
            [](const ZipSource& a, const ZipSource& b) {
              const std::string lower_a = lower_ascii(a.name);
              const std::string lower_b = lower_ascii(b.name);
              if (lower_a != lower_b) return lower_a < lower_b;
              return a.name < b.name;
            });
  for (size_t i = 1; i < ordered.size(); ++i) {
    if (ordered[i].name == ordered[i - 1].name) {
      error = "duplicate ZIP entry name: " + ordered[i].name;
      return false;
    }
  }

  std::ofstream out(from_utf8(target), std::ios::binary | std::ios::trunc);
  if (!out) {
    error = "Cannot create ZIP: " + target;
    return false;
  }

  std::vector<CentralRecord> records;
  records.reserve(ordered.size());
  std::vector<std::string> compressed_temps;

  for (const ZipSource& source : ordered) {
    const std::string compressed_path =
        temp_path_for(target, ".dater-zipdata-");
    compressed_temps.push_back(compressed_path);
    DeflateFile sink;
    if (source.source_entry.empty()) {
      if (!deflate_loose_file(source.path, !source.expected_sha1.empty(),
                              compressed_path, sink, error)) {
        break;
      }
    } else {
      if (!deflate_zip_entry(source.path, source.source_entry,
                             !source.expected_sha1.empty(), compressed_path,
                             sink, error)) {
        break;
      }
    }

    const uint32_t crc = sink.crc.final();
    const uint64_t uncompressed_size = sink.size;
    std::string sha1;
    if (!source.expected_sha1.empty()) {
      sha1 = to_hex(sink.sha1.final().data(), 20);
    }
    if (source.has_expected) {
      if (uncompressed_size != source.expected_size ||
          crc != source.expected_crc ||
          (!source.expected_sha1.empty() && sha1 != source.expected_sha1)) {
        error = "source content mismatch for \"" + source.name + "\"";
        break;
      }
    }

    uint64_t compressed_size = 0;
    if (uncompressed_size == 0) {
      // Canonical empty deflate stream.
      std::ofstream empty(from_utf8(compressed_path),
                          std::ios::binary | std::ios::trunc);
      const char canonical_empty[2] = {0x03, 0x00};
      empty.write(canonical_empty, 2);
      empty.close();
      compressed_size = 2;
    } else {
      std::error_code ec;
      compressed_size = fs::file_size(from_utf8(compressed_path), ec);
      if (ec) {
        error = "Cannot measure compressed data: " + source.name;
        break;
      }
    }
    if (compressed_size > 0xFFFFFFFFu || uncompressed_size > 0xFFFFFFFFu) {
      error = "entry too large for non-Zip64 output: " + source.name;
      break;
    }

    const uint16_t flags =
        has_non_ascii(source.name) ? (kFlagMaxCompression | kFlagUtf8)
                                   : kFlagMaxCompression;
    uint32_t local_offset = 0;
    if (!current_offset(out, local_offset, error)) {
      out.close();
      std::error_code ignored;
      fs::remove(from_utf8(target), ignored);
      return false;
    }
    write_u32(out, 0x04034b50u);
    write_u16(out, kVersionNeeded);
    write_u16(out, flags);
    write_u16(out, kDeflateMethod);
    write_u16(out, kDosTime);
    write_u16(out, kDosDate);
    write_u32(out, crc);
    write_u32(out, static_cast<uint32_t>(compressed_size));
    write_u32(out, static_cast<uint32_t>(uncompressed_size));
    write_u16(out, static_cast<uint16_t>(source.name.size()));
    write_u16(out, 0);
    out.write(source.name.data(),
              static_cast<std::streamsize>(source.name.size()));
    if (!out) {
      error = "Cannot write ZIP local header: " + source.name;
      break;
    }
    if (!copy_file_bytes(compressed_path, out, error)) break;

    CentralRecord record;
    record.name = source.name;
    record.crc = crc;
    record.compressed_size = static_cast<uint32_t>(compressed_size);
    record.uncompressed_size = static_cast<uint32_t>(uncompressed_size);
    record.local_offset = local_offset;
    record.flags = flags;
    records.push_back(std::move(record));
  }

  for (const std::string& temp : compressed_temps) {
    std::error_code ignored;
    fs::remove(from_utf8(temp), ignored);
  }

  if (!error.empty()) {
    out.close();
    std::error_code ignored;
    fs::remove(from_utf8(target), ignored);
    return false;
  }

  uint32_t central_offset = 0;
  if (!current_offset(out, central_offset, error)) {
    out.close();
    std::error_code ignored;
    fs::remove(from_utf8(target), ignored);
    return false;
  }
  const std::string central = central_directory(records);
  Crc32 central_crc;
  central_crc.update(reinterpret_cast<const uint8_t*>(central.data()),
                     central.size());
  const std::string comment =
      "TORRENTZIPPED-" + upper_ascii(crc32_hex(central_crc.final()));

  out.write(central.data(), static_cast<std::streamsize>(central.size()));
  write_u32(out, 0x06054b50u);
  write_u16(out, 0);
  write_u16(out, 0);
  write_u16(out, static_cast<uint16_t>(records.size()));
  write_u16(out, static_cast<uint16_t>(records.size()));
  write_u32(out, static_cast<uint32_t>(central.size()));
  write_u32(out, central_offset);
  write_u16(out, static_cast<uint16_t>(comment.size()));
  out.write(comment.data(), static_cast<std::streamsize>(comment.size()));
  out.flush();
  if (!out) {
    error = "Cannot finish ZIP: " + target;
    out.close();
    std::error_code ignored;
    fs::remove(from_utf8(target), ignored);
    return false;
  }
  out.close();
  return true;
}

bool zip_verify_sources(const std::string& zip_path,
                        const std::vector<ZipSource>& sources,
                        std::string& error) {
  error.clear();
  std::vector<ZipEntryMeta> entries;
  if (!zip_list_meta(zip_path, entries, error)) return false;
  if (entries.size() != sources.size()) {
    error = "ZIP entry count mismatch";
    return false;
  }
  std::map<std::string, const ZipEntryMeta*> by_name;
  for (const ZipEntryMeta& entry : entries) {
    if (entry.is_dir) {
      error = "Unexpected directory entry in repacked ZIP: " + entry.name;
      return false;
    }
    by_name[entry.name] = &entry;
  }
  bool need_sha1 = false;
  for (const ZipSource& source : sources) {
    if (!source.expected_sha1.empty()) need_sha1 = true;
    const auto found = by_name.find(source.name);
    if (found == by_name.end()) {
      error = "Missing ZIP entry: " + source.name;
      return false;
    }
    const ZipEntryMeta& entry = *found->second;
    if (source.has_expected) {
      if (entry.size != source.expected_size) {
        error = "Size mismatch for ZIP entry: " + source.name;
        return false;
      }
      if (entry.crc != source.expected_crc) {
        error = "CRC mismatch for ZIP entry: " + source.name;
        return false;
      }
    }
  }
  if (need_sha1) {
    if (!zip_hash_entries(zip_path, entries, false, true, error)) return false;
    std::map<std::string, const ZipEntryMeta*> hashed;
    for (const ZipEntryMeta& entry : entries) hashed[entry.name] = &entry;
    for (const ZipSource& source : sources) {
      if (source.expected_sha1.empty()) continue;
      const auto found = hashed.find(source.name);
      if (found == hashed.end() || found->second->sha1 != source.expected_sha1) {
        error = "SHA1 mismatch for ZIP entry: " + source.name;
        return false;
      }
    }
  }
  return true;
}

bool zip_is_byte_identical_to_reference(const std::string& left,
                                        const std::string& right,
                                        std::string& error) {
  error.clear();
  std::ifstream a(from_utf8(left), std::ios::binary);
  std::ifstream b(from_utf8(right), std::ios::binary);
  if (!a || !b) {
    error = "Cannot open ZIP for comparison";
    return false;
  }
  std::array<char, 64 * 1024> buffer_a{};
  std::array<char, 64 * 1024> buffer_b{};
  while (a && b) {
    a.read(buffer_a.data(), static_cast<std::streamsize>(buffer_a.size()));
    b.read(buffer_b.data(), static_cast<std::streamsize>(buffer_b.size()));
    const std::streamsize got_a = a.gcount();
    const std::streamsize got_b = b.gcount();
    if (got_a != got_b) return false;
    if (got_a > 0 &&
        std::memcmp(buffer_a.data(), buffer_b.data(),
                    static_cast<size_t>(got_a)) != 0) {
      return false;
    }
  }
  return a.eof() && b.eof();
}

}  // namespace dater
