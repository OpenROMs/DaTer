#include "dat_parser.h"

#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "common.h"
#include "xml.h"

namespace dater {
namespace {

std::string attr(const xml::StartElement& element, const std::string& name) {
  for (const auto& item : element.attributes) {
    if (item.name == name) return item.value;
  }
  return {};
}

uint64_t parse_u64(const std::string& value, bool& ok) {
  const std::string text = trim(value);
  if (text.empty() || text.front() == '-') {
    ok = false;
    return 0;
  }
  char* end = nullptr;
  const unsigned long long parsed = std::strtoull(text.c_str(), &end, 10);
  ok = end != nullptr && *end == '\0';
  return static_cast<uint64_t>(parsed);
}

Rom rom_from(const xml::StartElement& element) {
  Rom rom;
  rom.name = attr(element, "name");
  bool size_ok = false;
  rom.size = parse_u64(attr(element, "size"), size_ok);
  rom.has_size = size_ok;
  rom.crc = normalize_crc(attr(element, "crc"));
  rom.md5 = normalize_md5(attr(element, "md5"));
  rom.sha1 = normalize_sha1(attr(element, "sha1"));
  rom.merge = attr(element, "merge");
  rom.nodump = lower_ascii(attr(element, "status")) == "nodump";
  return rom;
}

Disk disk_from(const xml::StartElement& element) {
  Disk disk;
  disk.name = attr(element, "name");
  disk.sha1 = normalize_sha1(attr(element, "sha1"));
  disk.merge = attr(element, "merge");
  return disk;
}

class LogiqxBuilder {
 public:
  explicit LogiqxBuilder(Dat& dat) : dat_(dat) {}

  void on_start(const xml::StartElement& element) {
    stack_.push_back(element.name);
    if (element.name == "header") {
      in_header_ = true;
    } else if (element.name == "game" || element.name == "machine") {
      in_game_ = true;
      game_ = Game{};
      game_.name = attr(element, "name");
      game_.cloneof = attr(element, "cloneof");
    } else if (element.name == "rom" && in_game_) {
      game_.roms.push_back(rom_from(element));
    } else if (element.name == "disk" && in_game_) {
      game_.disks.push_back(disk_from(element));
    } else if (in_game_ && element.name == "description") {
      begin_capture(Field::GameDescription);
    } else if (in_header_ && !in_game_) {
      if (element.name == "name") begin_capture(Field::HeaderName);
      else if (element.name == "description") begin_capture(Field::HeaderDescription);
      else if (element.name == "version") begin_capture(Field::HeaderVersion);
      else if (element.name == "author") begin_capture(Field::HeaderAuthor);
      else if (element.name == "homepage" || element.name == "url") {
        begin_capture(Field::HeaderHomepage);
      }
    }
  }

  void on_text(const std::string& text) {
    if (field_ != Field::None) field_text_ += text;
  }

  void on_end(const std::string& name) {
    if (field_ != Field::None && name == capture_tag_) {
      const std::string value = trim(field_text_);
      switch (field_) {
        case Field::HeaderName: dat_.name = value; break;
        case Field::HeaderDescription: dat_.description = value; break;
        case Field::HeaderVersion: dat_.version = value; break;
        case Field::HeaderAuthor: dat_.author = value; break;
        case Field::HeaderHomepage: dat_.homepage = value; break;
        case Field::GameDescription: game_.description = value; break;
        case Field::None: break;
      }
      field_ = Field::None;
      field_text_.clear();
      capture_tag_.clear();
    }
    if (name == "game" || name == "machine") {
      if (in_game_) dat_.games.push_back(std::move(game_));
      game_ = Game{};
      in_game_ = false;
    } else if (name == "header") {
      in_header_ = false;
    }
    if (!stack_.empty()) stack_.pop_back();
  }

 private:
  enum class Field {
    None,
    HeaderName,
    HeaderDescription,
    HeaderVersion,
    HeaderAuthor,
    HeaderHomepage,
    GameDescription
  };

  void begin_capture(Field field) {
    field_ = field;
    field_text_.clear();
    capture_tag_ = stack_.empty() ? std::string() : stack_.back();
  }

  Dat& dat_;
  std::vector<std::string> stack_;
  bool in_header_ = false;
  bool in_game_ = false;
  Game game_;
  Field field_ = Field::None;
  std::string field_text_;
  std::string capture_tag_;
};

using ScanFn = std::function<bool(const xml::StartHandler&, const xml::EndHandler&,
                                  const xml::TextHandler&, std::string&)>;

bool parse_logiqx_with(const ScanFn& scan, Dat& out, std::string& error) {
  out = Dat{};
  LogiqxBuilder builder(out);
  const bool ok = scan(
      [&builder](const xml::StartElement& element) { builder.on_start(element); },
      [&builder](const std::string& name) { builder.on_end(name); },
      [&builder](const std::string& text) { builder.on_text(text); }, error);
  if (!ok) return false;
  if (out.games.empty() && out.name.empty()) {
    error = "Logiqx DAT contains no games";
    return false;
  }
  return true;
}

class Tokenizer {
 public:
  enum class Type { End, LParen, RParen, Word };

  struct Token {
    Type type = Type::End;
    std::string text;
  };

  explicit Tokenizer(std::istream& in) : in_(in) {}

  bool next(Token& token, std::string& error) {
    int c = skip_space();
    if (c == EOF) {
      token = Token{};
      return true;
    }
    c = in_.get();
    if (c == '(') {
      token.type = Type::LParen;
      token.text = "(";
      return true;
    }
    if (c == ')') {
      token.type = Type::RParen;
      token.text = ")";
      return true;
    }
    if (c == '"') {
      token.type = Type::Word;
      token.text.clear();
      while (true) {
        const int ch = in_.get();
        if (ch == EOF) {
          error = "Unterminated quoted string in ClrMamePro DAT";
          return false;
        }
        if (ch == '\\') {
          const int escaped = in_.get();
          if (escaped == EOF) {
            error = "Unterminated escape in ClrMamePro DAT";
            return false;
          }
          token.text.push_back(static_cast<char>(escaped));
        } else if (ch == '"') {
          break;
        } else {
          token.text.push_back(static_cast<char>(ch));
        }
      }
      return true;
    }
    token.type = Type::Word;
    token.text.clear();
    token.text.push_back(static_cast<char>(c));
    while (true) {
      const int ch = in_.peek();
      if (ch == EOF || is_space(static_cast<char>(ch)) || ch == '(' || ch == ')' ||
          ch == '"') {
        break;
      }
      token.text.push_back(static_cast<char>(in_.get()));
    }
    return true;
  }

 private:
  int skip_space() {
    while (true) {
      int c = in_.peek();
      if (c == EOF) return EOF;
      if (is_space(static_cast<char>(c))) {
        in_.get();
        continue;
      }
      if (c == '#') {
        while (true) {
          const int ch = in_.get();
          if (ch == EOF || ch == '\n') break;
        }
        continue;
      }
      return c;
    }
  }

  std::istream& in_;
};

struct Block {
  std::vector<std::pair<std::string, std::string>> values;
  std::vector<std::pair<std::string, Block>> children;

  std::string get(const std::string& key) const {
    for (const auto& item : values) {
      if (item.first == key) return item.second;
    }
    return {};
  }
};

bool parse_block(Tokenizer& tokenizer, Block& block, int depth,
                 std::string& error) {
  if (depth > 32) {
    error = "ClrMamePro DAT nesting is too deep";
    return false;
  }
  while (true) {
    Tokenizer::Token token;
    if (!tokenizer.next(token, error)) return false;
    if (token.type == Tokenizer::Type::End) {
      error = "Unterminated block in ClrMamePro DAT";
      return false;
    }
    if (token.type == Tokenizer::Type::RParen) return true;
    if (token.type != Tokenizer::Type::Word) {
      error = "Unexpected token in ClrMamePro DAT";
      return false;
    }
    Tokenizer::Token value;
    if (!tokenizer.next(value, error)) return false;
    if (value.type == Tokenizer::Type::LParen) {
      Block child;
      if (!parse_block(tokenizer, child, depth + 1, error)) return false;
      block.children.emplace_back(token.text, std::move(child));
    } else if (value.type == Tokenizer::Type::Word) {
      block.values.emplace_back(token.text, value.text);
    } else {
      error = "Missing value for '" + token.text + "' in ClrMamePro DAT";
      return false;
    }
  }
}

Rom rom_from_block(const Block& block) {
  Rom rom;
  rom.name = block.get("name");
  bool size_ok = false;
  rom.size = parse_u64(block.get("size"), size_ok);
  rom.has_size = size_ok;
  rom.crc = normalize_crc(block.get("crc"));
  rom.md5 = normalize_md5(block.get("md5"));
  rom.sha1 = normalize_sha1(block.get("sha1"));
  rom.merge = block.get("merge");
  const std::string flags = lower_ascii(block.get("flags"));
  const std::string status = lower_ascii(block.get("status"));
  rom.nodump = flags.find("nodump") != std::string::npos || status == "nodump";
  return rom;
}

Disk disk_from_block(const Block& block) {
  Disk disk;
  disk.name = block.get("name");
  disk.sha1 = normalize_sha1(block.get("sha1"));
  disk.merge = block.get("merge");
  return disk;
}

bool parse_clrmamepro_stream(std::istream& in, Dat& out, std::string& error) {
  out = Dat{};
  Tokenizer tokenizer(in);
  while (true) {
    Tokenizer::Token token;
    if (!tokenizer.next(token, error)) return false;
    if (token.type == Tokenizer::Type::End) break;
    if (token.type != Tokenizer::Type::Word) {
      error = "Unexpected token at top level of ClrMamePro DAT";
      return false;
    }
    Tokenizer::Token paren;
    if (!tokenizer.next(paren, error)) return false;
    if (paren.type != Tokenizer::Type::LParen) {
      error = "Expected '(' after '" + token.text + "'";
      return false;
    }
    Block block;
    if (!parse_block(tokenizer, block, 0, error)) return false;

    if (token.text == "clrmamepro") {
      out.name = block.get("name");
      out.description = block.get("description");
      out.version = block.get("version");
      out.author = block.get("author");
      out.homepage = block.get("homepage");
      if (out.homepage.empty()) out.homepage = block.get("url");
    } else if (token.text == "game") {
      Game game;
      game.name = block.get("name");
      game.description = block.get("description");
      game.cloneof = block.get("cloneof");
      for (const auto& child : block.children) {
        if (child.first == "rom") {
          game.roms.push_back(rom_from_block(child.second));
        } else if (child.first == "disk") {
          game.disks.push_back(disk_from_block(child.second));
        }
      }
      if (!game.name.empty()) out.games.push_back(std::move(game));
    }
  }
  if (out.games.empty() && out.name.empty()) {
    error = "ClrMamePro DAT contains no games";
    return false;
  }
  return true;
}

}  // namespace

std::string normalize_crc(const std::string& value) {
  std::string crc = lower_ascii(trim(value));
  if (crc.rfind("0x", 0) == 0) crc = crc.substr(2);
  if (crc.empty()) return {};
  for (char c : crc) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return {};
  }
  if (crc.size() > 8) return {};
  if (crc.size() < 8) crc.insert(crc.begin(), 8 - crc.size(), '0');
  return crc;
}

std::string normalize_md5(const std::string& value) {
  const std::string md5 = lower_ascii(trim(value));
  if (md5.size() != 32) return {};
  for (char c : md5) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return {};
  }
  return md5;
}

std::string normalize_sha1(const std::string& value) {
  const std::string sha1 = lower_ascii(trim(value));
  if (sha1.size() != 40) return {};
  for (char c : sha1) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return {};
  }
  return sha1;
}

DatFormat detect_dat_format(const std::string& path, std::string& error) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "DAT file not found: " + path;
    return DatFormat::Unknown;
  }
  std::string head(4096, '\0');
  in.read(&head[0], static_cast<std::streamsize>(head.size()));
  head.resize(static_cast<size_t>(in.gcount()));
  if (head.size() >= 3 && static_cast<unsigned char>(head[0]) == 0xEF &&
      static_cast<unsigned char>(head[1]) == 0xBB &&
      static_cast<unsigned char>(head[2]) == 0xBF) {
    head.erase(0, 3);
  }
  const std::string trimmed = trim(head);
  if (trimmed.empty()) {
    error = "DAT file is empty: " + path;
    return DatFormat::Unknown;
  }
  if (trimmed[0] == '<') return DatFormat::LogiqxXml;
  const std::string lowered = lower_ascii(trimmed);
  if (lowered.rfind("clrmamepro", 0) == 0 || lowered.rfind("emulator", 0) == 0) {
    return DatFormat::ClrMamePro;
  }
  if (lowered.find("<datafile") != std::string::npos ||
      lowered.find("<mame") != std::string::npos) {
    return DatFormat::LogiqxXml;
  }
  if (ends_with_icase(path, ".xml")) return DatFormat::LogiqxXml;
  if (ends_with_icase(path, ".dat")) return DatFormat::ClrMamePro;
  error = "Unrecognised DAT format: " + path;
  return DatFormat::Unknown;
}

bool parse_dat_file(const std::string& path, Dat& out, std::string& error) {
  error.clear();
  const DatFormat format = detect_dat_format(path, error);
  if (format == DatFormat::Unknown) return false;
  out = Dat{};
  out.path = path;
  bool ok = false;
  if (format == DatFormat::LogiqxXml) {
    ok = parse_logiqx_file(path, out, error);
  } else {
    ok = parse_clrmamepro_file(path, out, error);
  }
  if (!ok) return false;
  out.path = path;
  if (out.name.empty()) {
    out.name = to_utf8(from_utf8(path).stem());
  }
  if (out.description.empty()) out.description = out.name;
  return true;
}

bool parse_logiqx_file(const std::string& path, Dat& out, std::string& error) {
  const bool ok = parse_logiqx_with(
      [&path](const xml::StartHandler& on_start, const xml::EndHandler& on_end,
              const xml::TextHandler& on_text, std::string& scan_error) {
        return xml::scan_file(path, on_start, on_end, on_text, scan_error);
      },
      out, error);
  if (ok) out.path = path;
  return ok;
}

bool parse_logiqx_string(const std::string& xml, Dat& out, std::string& error) {
  return parse_logiqx_with(
      [&xml](const xml::StartHandler& on_start, const xml::EndHandler& on_end,
             const xml::TextHandler& on_text, std::string& scan_error) {
        return xml::scan_string(xml, on_start, on_end, on_text, scan_error);
      },
      out, error);
}

bool parse_clrmamepro_file(const std::string& path, Dat& out,
                           std::string& error) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "DAT file not found: " + path;
    return false;
  }
  const bool ok = parse_clrmamepro_stream(in, out, error);
  if (ok) out.path = path;
  return ok;
}

bool parse_clrmamepro_string(const std::string& text, Dat& out,
                             std::string& error) {
  std::istringstream in(text);
  return parse_clrmamepro_stream(in, out, error);
}

}  // namespace dater
