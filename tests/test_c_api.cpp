#include <string>

#include "catch.hpp"
#include "dater.h"
#include "nlohmann/json.hpp"
#include "test_util.h"

TEST_CASE("C ABI exposes the version") {
  REQUIRE(std::string(dater_version()) == DATER_VERSION);
  REQUIRE(std::string(dater_last_error()).empty());
}

TEST_CASE("C ABI returns a JSON audit report") {
  const std::string dat = test_util::fixture_dir() + "/sample.dat";
  const std::string folder = test_util::fixture_dir() + "/roms";
  char* error = nullptr;
  char* json_text = dater_audit_json(dat.c_str(), folder.c_str(), nullptr, &error);
  REQUIRE(json_text != nullptr);
  REQUIRE(error == nullptr);

  const auto json = nlohmann::json::parse(json_text);
  REQUIRE(json["stats"]["total"] == 5);
  REQUIRE(json["stats"]["correct"] == 2);
  REQUIRE(json["stats"]["missing"] == 1);
  dater_free_string(json_text);
}

TEST_CASE("C ABI honours options") {
  const std::string dat = test_util::fixture_dir() + "/sample.dat";
  const std::string folder = test_util::fixture_dir() + "/roms";
  DaTerAuditOptions options{};
  options.hash_md5 = 1;
  options.hash_sha1 = 1;
  options.threads = 2;
  char* error = nullptr;
  char* json_text =
      dater_audit_json(dat.c_str(), folder.c_str(), &options, &error);
  REQUIRE(json_text != nullptr);
  REQUIRE(error == nullptr);
  const auto json = nlohmann::json::parse(json_text);
  REQUIRE(json["options"]["threads"] == 2);
  REQUIRE(json["options"]["md5"] == true);
  REQUIRE(json["options"]["sha1"] == true);
  dater_free_string(json_text);
}

TEST_CASE("C ABI reports errors without leaking") {
  char* error = nullptr;
  char* json_text = dater_audit_json("missing.dat", "missing-folder", nullptr, &error);
  REQUIRE(json_text == nullptr);
  REQUIRE(error != nullptr);
  REQUIRE(std::string(error).find("missing.dat") != std::string::npos);
  REQUIRE(std::string(dater_last_error()) == error);
  dater_free_string(error);

  error = nullptr;
  REQUIRE(dater_audit_json(nullptr, "folder", nullptr, &error) == nullptr);
  REQUIRE(error != nullptr);
  dater_free_string(error);
}
