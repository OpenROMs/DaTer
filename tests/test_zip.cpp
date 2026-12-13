#include <string>
#include <vector>

#include "catch.hpp"
#include "hash.h"
#include "test_util.h"
#include "zip.h"

TEST_CASE("zip_list_meta reads central directory without extracting") {
  test_util::TempDir dir("zip");
  const auto path = dir.path() / "sample.zip";
  const std::string first = "hello world\n";
  const std::string second = "second entry";
  REQUIRE(test_util::make_zip(path, {{"hello.txt", first}, {"nested/second.bin", second}}));

  std::vector<dater::ZipEntryMeta> entries;
  std::string error;
  REQUIRE(dater::zip_list_meta(path.string(), entries, error));
  REQUIRE(error.empty());
  REQUIRE(entries.size() == 2);

  dater::FileHashes expected;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(first.data()), first.size(),
                    false, false, expected);
  REQUIRE(entries[0].name == "hello.txt");
  REQUIRE(entries[0].size == first.size());
  REQUIRE(entries[0].crc == expected.crc);

  REQUIRE(entries[1].name == "nested/second.bin");
  REQUIRE(entries[1].size == second.size());
}

TEST_CASE("zip_hash_entries streams MD5 and SHA1") {
  test_util::TempDir dir("ziphash");
  const auto path = dir.path() / "sample.zip";
  const std::string content = "DaTer fixture ROM A\n";
  REQUIRE(test_util::make_zip(path, {{"a.bin", content}}));

  std::vector<dater::ZipEntryMeta> entries;
  std::string error;
  REQUIRE(dater::zip_list_meta(path.string(), entries, error));
  REQUIRE(dater::zip_hash_entries(path.string(), entries, true, true, error));
  REQUIRE(entries.size() == 1);
  REQUIRE(entries[0].md5 == "37500bbb5dd1940277210c01849197d6");
  REQUIRE(entries[0].sha1 == "1abca87a754f6adf466f6a82d148f74f9a2cf6ae");
  REQUIRE(entries[0].crc == 0xcb46e51eu);
}

TEST_CASE("is_zip_file distinguishes archives from plain files") {
  test_util::TempDir dir("zipmagic");
  const auto zip = dir.path() / "a.zip";
  const auto text = dir.path() / "b.bin";
  REQUIRE(test_util::make_zip(zip, {{"x", "y"}}));
  test_util::write_text(text, "not a zip");
  REQUIRE(dater::is_zip_file(zip.string()));
  REQUIRE_FALSE(dater::is_zip_file(text.string()));
}

TEST_CASE("zip_list_meta reports invalid archives") {
  test_util::TempDir dir("zipbad");
  const auto path = dir.path() / "bad.zip";
  test_util::write_text(path, "this is not a zip archive");
  std::vector<dater::ZipEntryMeta> entries;
  std::string error;
  REQUIRE_FALSE(dater::zip_list_meta(path.string(), entries, error));
  REQUIRE_FALSE(error.empty());
}
