#include <string>
#include <vector>

#include "catch.hpp"
#include "xml.h"

using dater::xml::StartElement;
namespace xml = dater::xml;

namespace {

struct Event {
  enum class Kind { Start, End, Text } kind;
  std::string name;
  std::string text;
  std::vector<xml::Attribute> attributes;
  bool self_closing = false;
};

std::vector<Event> scan(const std::string& document, std::string& error) {
  std::vector<Event> events;
  const bool ok = xml::scan_string(
      document,
      [&events](const StartElement& element) {
        Event event;
        event.kind = Event::Kind::Start;
        event.name = element.name;
        event.attributes = element.attributes;
        event.self_closing = element.self_closing;
        events.push_back(std::move(event));
      },
      [&events](const std::string& name) {
        Event event;
        event.kind = Event::Kind::End;
        event.name = name;
        events.push_back(std::move(event));
      },
      [&events](const std::string& text) {
        Event event;
        event.kind = Event::Kind::Text;
        event.text = text;
        events.push_back(std::move(event));
      },
      error);
  REQUIRE(ok);
  return events;
}

std::string attribute(const Event& event, const std::string& name) {
  for (const auto& item : event.attributes) {
    if (item.name == name) return item.value;
  }
  return {};
}

}  // namespace

TEST_CASE("decode_entities handles named and numeric references") {
  using dater::xml::decode_entities;
  REQUIRE(decode_entities("a &amp; b &lt; c &gt; d &quot;e&quot; &apos;f&apos;") ==
          "a & b < c > d \"e\" 'f'");
  REQUIRE(decode_entities("&#65;&#66;&#67;") == "ABC");
  REQUIRE(decode_entities("&#x41;&#X42;") == "AB");
  REQUIRE(decode_entities("caf&#233;") == "caf\xC3\xA9");
  REQUIRE(decode_entities("&unknown; &; &") == "&unknown; &; &");
}

TEST_CASE("scanner emits start, end, text and attributes") {
  std::string error;
  const auto events = scan(
      "<?xml version=\"1.0\"?><root a=\"1\" b='two'>hello<child/>world</root>",
      error);
  REQUIRE(error.empty());
  REQUIRE(events.size() == 6);
  REQUIRE(events[0].kind == Event::Kind::Start);
  REQUIRE(events[0].name == "root");
  REQUIRE(attribute(events[0], "a") == "1");
  REQUIRE(attribute(events[0], "b") == "two");
  REQUIRE(events[1].kind == Event::Kind::Text);
  REQUIRE(events[1].text == "hello");
  REQUIRE(events[2].kind == Event::Kind::Start);
  REQUIRE(events[2].name == "child");
  REQUIRE(events[2].self_closing);
  REQUIRE(events[3].kind == Event::Kind::End);
  REQUIRE(events[3].name == "child");
  REQUIRE(events[4].kind == Event::Kind::Text);
  REQUIRE(events[4].text == "world");
  REQUIRE(events[5].kind == Event::Kind::End);
  REQUIRE(events[5].name == "root");
}

TEST_CASE("scanner skips comments, CDATA and DOCTYPE") {
  std::string error;
  const auto events = scan(
      "<!DOCTYPE datafile [ <!ENTITY x \"y\"> ]>"
      "<!-- comment -->"
      "<datafile><name><![CDATA[raw <tag> & text]]></name></datafile>",
      error);
  REQUIRE(error.empty());
  bool found_cdata = false;
  for (const auto& event : events) {
    if (event.kind == Event::Kind::Text && event.text == "raw <tag> & text") {
      found_cdata = true;
    }
  }
  REQUIRE(found_cdata);
}

TEST_CASE("scanner decodes entities in attributes and text") {
  std::string error;
  const auto events = scan("<rom name=\"A &amp; B\">x &lt; y</rom>", error);
  REQUIRE(error.empty());
  REQUIRE(attribute(events[0], "name") == "A & B");
  REQUIRE(events[1].text == "x < y");
}

TEST_CASE("scanner reports unterminated markup") {
  std::string error;
  std::vector<Event> events;
  const bool ok = dater::xml::scan_string(
      "<root><broken", [](const StartElement&) {}, [](const std::string&) {},
      [](const std::string&) {}, error);
  REQUIRE_FALSE(ok);
  REQUIRE_FALSE(error.empty());
}
