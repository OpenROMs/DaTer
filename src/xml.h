#pragma once

#include <functional>
#include <string>
#include <vector>

namespace dater::xml {

struct Attribute {
  std::string name;
  std::string value;
};

struct StartElement {
  std::string name;
  std::vector<Attribute> attributes;
  bool self_closing = false;
};

using StartHandler = std::function<void(const StartElement&)>;
using EndHandler = std::function<void(const std::string&)>;
using TextHandler = std::function<void(const std::string&)>;

// Decodes the five predefined XML entities plus numeric character
// references (decimal and hexadecimal) into UTF-8.
std::string decode_entities(const std::string& value);

// Streaming scanner: the whole document is never held in memory, only a
// bounded sliding window plus the current tag.
bool scan_file(const std::string& path, const StartHandler& on_start,
               const EndHandler& on_end, const TextHandler& on_text,
               std::string& error);

// Same scanner over an in-memory document. Useful for tests and small
// embedded DAT fragments.
bool scan_string(const std::string& document, const StartHandler& on_start,
                 const EndHandler& on_end, const TextHandler& on_text,
                 std::string& error);

}  // namespace dater::xml
