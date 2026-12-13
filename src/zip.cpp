#include "zip.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <string>

#include "common.h"
#include "hash.h"
#include "miniz.h"

namespace dater {
namespace {

std::string normalized_name(std::string name) {
  std::replace(name.begin(), name.end(), '\\', '/');
  return name;
}

struct HashSink {
  Crc32 crc;
  Md5 md5;
  Sha1 sha1;
  bool want_md5 = false;
  bool want_sha1 = false;
};

size_t hash_sink_write(void* opaque, mz_uint64 /*file_ofs*/, const void* buf,
                       size_t n) {
  auto* sink = static_cast<HashSink*>(opaque);
  const auto* bytes = static_cast<const uint8_t*>(buf);
  sink->crc.update(bytes, n);
  if (sink->want_md5) sink->md5.update(bytes, n);
  if (sink->want_sha1) sink->sha1.update(bytes, n);
  return n;
}

}  // namespace

bool is_zip_file(const std::string& path) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) return false;
  char magic[4] = {};
  in.read(magic, sizeof(magic));
  if (in.gcount() != static_cast<std::streamsize>(sizeof(magic))) return false;
  const auto b = [&](int i) { return static_cast<unsigned char>(magic[i]); };
  if (b(0) != 'P' || b(1) != 'K') return false;
  return (b(2) == 3 && b(3) == 4) || (b(2) == 5 && b(3) == 6) ||
         (b(2) == 7 && b(3) == 8);
}

bool zip_list_meta(const std::string& path, std::vector<ZipEntryMeta>& entries,
                   std::string& error) {
  entries.clear();
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_file(&archive, path.c_str(), 0)) {
    error = "Cannot open ZIP archive: " + path;
    return false;
  }
  const mz_uint count = mz_zip_reader_get_num_files(&archive);
  entries.reserve(static_cast<size_t>(count));
  for (mz_uint i = 0; i < count; ++i) {
    mz_zip_archive_file_stat stat{};
    if (!mz_zip_reader_file_stat(&archive, i, &stat)) {
      mz_zip_reader_end(&archive);
      error = "Cannot read ZIP central directory: " + path;
      return false;
    }
    ZipEntryMeta entry;
    entry.name = normalized_name(stat.m_filename);
    entry.crc = stat.m_crc32;
    entry.size = stat.m_uncomp_size;
    entry.is_dir = stat.m_is_directory != 0;
    entries.push_back(std::move(entry));
  }
  mz_zip_reader_end(&archive);
  return true;
}

bool zip_hash_entries(const std::string& path,
                      std::vector<ZipEntryMeta>& entries, bool want_md5,
                      bool want_sha1, std::string& error) {
  if (!want_md5 && !want_sha1) return true;
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_file(&archive, path.c_str(), 0)) {
    error = "Cannot open ZIP archive: " + path;
    return false;
  }
  std::map<std::string, size_t> index_by_name;
  for (size_t i = 0; i < entries.size(); ++i) {
    index_by_name[entries[i].name] = i;
  }
  const mz_uint count = mz_zip_reader_get_num_files(&archive);
  for (mz_uint i = 0; i < count; ++i) {
    mz_zip_archive_file_stat stat{};
    if (!mz_zip_reader_file_stat(&archive, i, &stat)) {
      mz_zip_reader_end(&archive);
      error = "Cannot read ZIP central directory: " + path;
      return false;
    }
    if (stat.m_is_directory) continue;
    const auto found = index_by_name.find(normalized_name(stat.m_filename));
    if (found == index_by_name.end()) continue;
    HashSink sink;
    sink.want_md5 = want_md5;
    sink.want_sha1 = want_sha1;
    if (!mz_zip_reader_extract_to_callback(&archive, i, hash_sink_write, &sink,
                                           0)) {
      mz_zip_reader_end(&archive);
      error = "Cannot read ZIP entry: " + std::string(stat.m_filename);
      return false;
    }
    ZipEntryMeta& entry = entries[found->second];
    if (want_md5) {
      const auto digest = sink.md5.final();
      entry.md5 = to_hex(digest.data(), digest.size());
    }
    if (want_sha1) {
      const auto digest = sink.sha1.final();
      entry.sha1 = to_hex(digest.data(), digest.size());
    }
  }
  mz_zip_reader_end(&archive);
  return true;
}

}  // namespace dater
