#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "catch.hpp"
#include "hash.h"
#include "test_util.h"

namespace {

std::string md5_hex(const std::string& text) {
  dater::FileHashes hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                    true, false, hashes);
  return hashes.md5;
}

std::string sha1_hex(const std::string& text) {
  dater::FileHashes hashes;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                    false, true, hashes);
  return hashes.sha1;
}

uint32_t crc_of(const std::string& text) {
  dater::Crc32 crc;
  crc.update(reinterpret_cast<const uint8_t*>(text.data()), text.size());
  return crc.final();
}

}  // namespace

TEST_CASE("CRC32 matches the standard check vector") {
  REQUIRE(crc_of("123456789") == 0xCBF43926u);
  REQUIRE(dater::crc32_hex(crc_of("123456789")) == "cbf43926");
  REQUIRE(crc_of("") == 0u);
}

TEST_CASE("MD5 matches known vectors") {
  REQUIRE(md5_hex("") == "d41d8cd98f00b204e9800998ecf8427e");
  REQUIRE(md5_hex("abc") == "900150983cd24fb0d6963f7d28e17f72");
  REQUIRE(md5_hex("The quick brown fox jumps over the lazy dog") ==
          "9e107d9d372bb6826bd81d3542a419d6");
}

TEST_CASE("SHA1 matches known vectors") {
  REQUIRE(sha1_hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
  REQUIRE(sha1_hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
  REQUIRE(sha1_hex("The quick brown fox jumps over the lazy dog") ==
          "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
}

TEST_CASE("incremental hashing matches one-shot hashing") {
  std::string data;
  for (int i = 0; i < 100000; ++i) data.push_back(static_cast<char>(i * 31 + 7));

  dater::Crc32 crc;
  dater::Md5 md5;
  dater::Sha1 sha1;
  size_t offset = 0;
  while (offset < data.size()) {
    const size_t chunk = std::min<size_t>(997, data.size() - offset);
    const auto* bytes = reinterpret_cast<const uint8_t*>(data.data() + offset);
    crc.update(bytes, chunk);
    md5.update(bytes, chunk);
    sha1.update(bytes, chunk);
    offset += chunk;
  }
  dater::FileHashes one_shot;
  dater::hash_bytes(reinterpret_cast<const uint8_t*>(data.data()), data.size(),
                    true, true, one_shot);

  REQUIRE(crc.final() == one_shot.crc);
  const auto md5_digest = md5.final();
  const auto sha1_digest = sha1.final();
  REQUIRE(dater::to_hex(md5_digest.data(), md5_digest.size()) == one_shot.md5);
  REQUIRE(dater::to_hex(sha1_digest.data(), sha1_digest.size()) == one_shot.sha1);
}

TEST_CASE("hash_file streams a real file") {
  test_util::TempDir dir("hash");
  const auto path = dir.path() / "sample.bin";
  const std::string content = "DaTer fixture ROM A\n";
  test_util::write_text(path, content);

  dater::FileHashes hashes;
  std::string error;
  REQUIRE(dater::hash_file(path.string(), true, true, hashes, error));
  REQUIRE(error.empty());
  REQUIRE(hashes.size == content.size());
  REQUIRE(dater::crc32_hex(hashes.crc) == "cb46e51e");
  REQUIRE(hashes.md5 == "37500bbb5dd1940277210c01849197d6");
  REQUIRE(hashes.sha1 == "1abca87a754f6adf466f6a82d148f74f9a2cf6ae");
}

TEST_CASE("hash_file reports missing files") {
  dater::FileHashes hashes;
  std::string error;
  REQUIRE_FALSE(dater::hash_file("does/not/exist.bin", false, false, hashes, error));
  REQUIRE_FALSE(error.empty());
}
