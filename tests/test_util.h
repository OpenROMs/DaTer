#pragma once

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "miniz.h"

namespace test_util {

namespace fs = std::filesystem;

inline std::string fixture_dir() { return DATER_FIXTURE_DIR; }

inline fs::path unique_temp_dir(const std::string& tag) {
  static std::atomic<unsigned> counter{0};
  const fs::path base = fs::temp_directory_path() /
                        ("dater_test_" + tag + "_" +
                         std::to_string(counter.fetch_add(1)));
  std::error_code ec;
  fs::remove_all(base, ec);
  fs::create_directories(base);
  return base;
}

class TempDir {
 public:
  explicit TempDir(const std::string& tag) : path_(unique_temp_dir(tag)) {}
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path_, ec);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;

  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

inline void write_text(const fs::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

inline bool make_zip(const fs::path& path,
                     const std::vector<std::pair<std::string, std::string>>& entries) {
  mz_zip_archive archive{};
  if (!mz_zip_writer_init_file(&archive, path.string().c_str(), 0)) return false;
  for (const auto& entry : entries) {
    if (!mz_zip_writer_add_mem(&archive, entry.first.c_str(), entry.second.data(),
                               entry.second.size(), MZ_BEST_COMPRESSION)) {
      mz_zip_writer_end(&archive);
      return false;
    }
  }
  if (!mz_zip_writer_finalize_archive(&archive)) {
    mz_zip_writer_end(&archive);
    return false;
  }
  mz_zip_writer_end(&archive);
  return true;
}

}  // namespace test_util
