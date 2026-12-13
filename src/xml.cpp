#include "xml.h"

#include <cstdint>
#include <fstream>
#include <functional>
#include <string>

#include "common.h"

namespace dater::xml {
namespace {

int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

void append_utf8(std::string& out, uint32_t cp) {
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

using Feed = std::function<bool(std::string&)>;

bool scan_impl(const Feed& read_more, const StartHandler& on_start,
               const EndHandler& on_end, const TextHandler& on_text,
               std::string& error, const std::string& source) {
  std::string buffer;
  buffer.reserve(65536);
  size_t pos = 0;
  bool eof = false;

  auto pull = [&]() -> bool {
    if (eof) return false;
    const size_t before = buffer.size();
    if (!read_more(buffer) || buffer.size() == before) {
      eof = true;
      return false;
    }
    return true;
  };

  // Returns the offset of the '>' that closes the tag starting at `start`.
  // Quotes and DOCTYPE internal subsets ([ ... ]) are respected so a '>'
  // inside them does not terminate the tag early.
  auto ensure_tag_end = [&](size_t start) -> size_t {
    bool in_single = false;
    bool in_double = false;
    int bracket_depth = 0;
    while (true) {
      for (size_t i = start; i < buffer.size(); ++i) {
        const char c = buffer[i];
        if (in_single) {
          if (c == '\'') in_single = false;
        } else if (in_double) {
          if (c == '"') in_double = false;
        } else if (c == '\'') {
          in_single = true;
        } else if (c == '"') {
          in_double = true;
        } else if (c == '[') {
          ++bracket_depth;
        } else if (c == ']') {
          if (bracket_depth > 0) --bracket_depth;
        } else if (c == '>' && bracket_depth == 0) {
          return i;
        }
      }
      if (!pull()) return std::string::npos;
    }
  };

  while (true) {
    if (pos >= buffer.size()) {
      if (!pull()) break;
      continue;
    }
    const size_t lt = buffer.find('<', pos);
    if (lt == std::string::npos) {
      if (!eof) {
        if (pos > 0) {
          buffer.erase(0, pos);
          pos = 0;
        }
        if (!pull()) {
          if (on_text) on_text(decode_entities(buffer.substr(pos)));
          break;
        }
        continue;
      }
      if (on_text) on_text(decode_entities(buffer.substr(pos)));
      break;
    }
    if (lt > pos) {
      if (on_text) on_text(decode_entities(buffer.substr(pos, lt - pos)));
      pos = lt;
    }

    auto find_sequence = [&](const std::string& needle) -> size_t {
      size_t found = buffer.find(needle, pos + 1);
      while (found == std::string::npos && pull()) {
        found = buffer.find(needle, pos + 1);
      }
      return found;
    };

    if (buffer.compare(pos + 1, 3, "!--") == 0) {
      const size_t end = find_sequence("-->");
      if (end == std::string::npos) {
        error = "Unterminated XML comment in " + source;
        return false;
      }
      pos = end + 3;
      continue;
    }
    if (buffer.compare(pos + 1, 8, "![CDATA[") == 0) {
      const size_t end = find_sequence("]]>");
      if (end == std::string::npos) {
        error = "Unterminated CDATA section in " + source;
        return false;
      }
      if (on_text) on_text(buffer.substr(pos + 9, end - pos - 9));
      pos = end + 3;
      continue;
    }
    if (buffer.compare(pos + 1, 1, "?") == 0) {
      const size_t end = find_sequence("?>");
      if (end == std::string::npos) {
        error = "Unterminated XML processing instruction in " + source;
        return false;
      }
      pos = end + 2;
      continue;
    }

    const size_t gt = ensure_tag_end(pos + 1);
    if (gt == std::string::npos) {
      error = "Unterminated XML tag in " + source;
      return false;
    }
    const std::string tag = buffer.substr(pos + 1, gt - pos - 1);
    pos = gt + 1;

    // Declarations (<!DOCTYPE ...>) are skipped wholesale.
    if (!tag.empty() && tag[0] == '!') continue;

    std::string body = trim(tag);
    if (body.empty()) continue;
    bool closing = body[0] == '/';
    if (closing) body = trim(body.substr(1));
    bool self_closing = false;
    if (!body.empty() && body.back() == '/') {
      self_closing = true;
      body = trim(body.substr(0, body.size() - 1));
    }

    size_t cursor = 0;
    while (cursor < body.size() && !is_space(body[cursor]) && body[cursor] != '/') {
      ++cursor;
    }
    const std::string name = body.substr(0, cursor);
    if (name.empty()) continue;

    if (closing) {
      if (on_end) on_end(name);
      continue;
    }

    StartElement element;
    element.name = name;
    element.self_closing = self_closing;
    while (cursor < body.size()) {
      while (cursor < body.size() && is_space(body[cursor])) ++cursor;
      if (cursor >= body.size()) break;
      const size_t attr_start = cursor;
      while (cursor < body.size() && !is_space(body[cursor]) && body[cursor] != '=') {
        ++cursor;
      }
      if (cursor == attr_start) break;
      Attribute attr;
      attr.name = body.substr(attr_start, cursor - attr_start);
      while (cursor < body.size() && is_space(body[cursor])) ++cursor;
      if (cursor < body.size() && body[cursor] == '=') {
        ++cursor;
        while (cursor < body.size() && is_space(body[cursor])) ++cursor;
        if (cursor < body.size() && (body[cursor] == '"' || body[cursor] == '\'')) {
          const char quote = body[cursor++];
          const size_t value_start = cursor;
          while (cursor < body.size() && body[cursor] != quote) ++cursor;
          attr.value = decode_entities(body.substr(value_start, cursor - value_start));
          if (cursor < body.size()) ++cursor;
        }
      }
      element.attributes.push_back(std::move(attr));
    }

    if (on_start) on_start(element);
    if (self_closing && on_end) on_end(name);
  }

  return error.empty();
}

}  // namespace

std::string decode_entities(const std::string& value) {
  std::string out;
  out.reserve(value.size());
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] != '&') {
      out.push_back(value[i]);
      continue;
    }
    const size_t semi = value.find(';', i + 1);
    if (semi == std::string::npos || semi - i > 12) {
      out.push_back('&');
      continue;
    }
    const std::string entity = value.substr(i + 1, semi - i - 1);
    if (entity == "amp") {
      out.push_back('&');
    } else if (entity == "lt") {
      out.push_back('<');
    } else if (entity == "gt") {
      out.push_back('>');
    } else if (entity == "quot") {
      out.push_back('"');
    } else if (entity == "apos") {
      out.push_back('\'');
    } else if (!entity.empty() && entity[0] == '#') {
      uint32_t cp = 0;
      bool ok = false;
      if (entity.size() > 2 && (entity[1] == 'x' || entity[1] == 'X')) {
        for (size_t j = 2; j < entity.size(); ++j) {
          const int digit = hex_digit(entity[j]);
          if (digit < 0) {
            ok = false;
            break;
          }
          cp = cp * 16 + static_cast<uint32_t>(digit);
          ok = true;
        }
      } else if (entity.size() > 1) {
        for (size_t j = 1; j < entity.size(); ++j) {
          if (entity[j] < '0' || entity[j] > '9') {
            ok = false;
            break;
          }
          cp = cp * 10 + static_cast<uint32_t>(entity[j] - '0');
          ok = true;
        }
      }
      if (ok && cp <= 0x10FFFF) {
        append_utf8(out, cp);
      } else {
        out.append(value, i, semi - i + 1);
      }
    } else {
      out.append(value, i, semi - i + 1);
    }
    i = semi;
  }
  return out;
}

bool scan_file(const std::string& path, const StartHandler& on_start,
               const EndHandler& on_end, const TextHandler& on_text,
               std::string& error) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "DAT file not found: " + path;
    return false;
  }
  const Feed feed = [&in](std::string& buffer) -> bool {
    char chunk[65536];
    in.read(chunk, sizeof(chunk));
    const auto got = in.gcount();
    if (got <= 0) return false;
    buffer.append(chunk, static_cast<size_t>(got));
    return true;
  };
  return scan_impl(feed, on_start, on_end, on_text, error, path);
}

bool scan_string(const std::string& document, const StartHandler& on_start,
                 const EndHandler& on_end, const TextHandler& on_text,
                 std::string& error) {
  size_t offset = 0;
  const Feed feed = [&document, &offset](std::string& buffer) -> bool {
    if (offset >= document.size()) return false;
    const size_t take = std::min<size_t>(65536, document.size() - offset);
    buffer.append(document, offset, take);
    offset += take;
    return true;
  };
  return scan_impl(feed, on_start, on_end, on_text, error, "<string>");
}

}  // namespace dater::xml
