#include "hash.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

#include "common.h"

namespace dater {
namespace {

inline uint32_t rotl32(uint32_t value, uint32_t count) {
  return (value << count) | (value >> (32 - count));
}

const std::array<uint32_t, 256>& crc_table() {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> result{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t value = i;
      for (int bit = 0; bit < 8; ++bit) {
        value = (value & 1u) ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
      }
      result[i] = value;
    }
    return result;
  }();
  return table;
}

}  // namespace

void Crc32::update(const uint8_t* data, size_t length) {
  const auto& table = crc_table();
  for (size_t i = 0; i < length; ++i) {
    state_ = table[(state_ ^ data[i]) & 0xFF] ^ (state_ >> 8);
  }
}

uint32_t Crc32::final() const { return state_ ^ 0xFFFFFFFFu; }

void Md5::update(const uint8_t* data, size_t length) {
  total_ += length;
  while (length > 0) {
    const size_t take = std::min(length, sizeof(buffer_) - buffer_len_);
    std::memcpy(buffer_ + buffer_len_, data, take);
    buffer_len_ += take;
    data += take;
    length -= take;
    if (buffer_len_ == sizeof(buffer_)) {
      transform(buffer_);
      buffer_len_ = 0;
    }
  }
}

void Md5::transform(const uint8_t block[64]) {
  static const uint32_t k[64] = {
      0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu,
      0x4787c62au, 0xa8304613u, 0xfd469501u, 0x698098d8u, 0x8b44f7afu,
      0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u, 0xa679438eu,
      0x49b40821u, 0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau,
      0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u, 0x21e1cde6u,
      0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u,
      0x676f02d9u, 0x8d2a4c8au, 0xfffa3942u, 0x8771f681u, 0x6d9d6122u,
      0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
      0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u, 0xd9d4d039u,
      0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u, 0xf4292244u, 0x432aff97u,
      0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du,
      0x85845dd1u, 0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u,
      0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u};
  static const uint32_t s[64] = {
      7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
      5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
      4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
      6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

  uint32_t m[16];
  for (int i = 0; i < 16; ++i) {
    m[i] = static_cast<uint32_t>(block[i * 4]) |
           (static_cast<uint32_t>(block[i * 4 + 1]) << 8) |
           (static_cast<uint32_t>(block[i * 4 + 2]) << 16) |
           (static_cast<uint32_t>(block[i * 4 + 3]) << 24);
  }

  uint32_t a = a_, b = b_, c = c_, d = d_;
  for (uint32_t i = 0; i < 64; ++i) {
    uint32_t f = 0;
    uint32_t g = 0;
    if (i < 16) {
      f = (b & c) | (~b & d);
      g = i;
    } else if (i < 32) {
      f = (d & b) | (~d & c);
      g = (5 * i + 1) % 16;
    } else if (i < 48) {
      f = b ^ c ^ d;
      g = (3 * i + 5) % 16;
    } else {
      f = c ^ (b | ~d);
      g = (7 * i) % 16;
    }
    const uint32_t tmp = d;
    d = c;
    c = b;
    b = b + rotl32(a + f + k[i] + m[g], s[i]);
    a = tmp;
  }
  a_ += a;
  b_ += b;
  c_ += c;
  d_ += d;
}

std::array<uint8_t, 16> Md5::final() {
  const uint64_t bit_length = total_ * 8;
  uint8_t padding[72]{};
  padding[0] = 0x80;
  const size_t pad_length =
      (buffer_len_ < 56) ? (56 - buffer_len_) : (120 - buffer_len_);
  update(padding, pad_length);
  uint8_t length[8];
  for (int i = 0; i < 8; ++i) {
    length[i] = static_cast<uint8_t>((bit_length >> (8 * i)) & 0xFF);
  }
  update(length, 8);

  std::array<uint8_t, 16> out{};
  const uint32_t words[4] = {a_, b_, c_, d_};
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      out[i * 4 + j] = static_cast<uint8_t>((words[i] >> (8 * j)) & 0xFF);
    }
  }
  return out;
}

void Sha1::update(const uint8_t* data, size_t length) {
  total_ += length;
  while (length > 0) {
    const size_t take = std::min(length, sizeof(buffer_) - buffer_len_);
    std::memcpy(buffer_ + buffer_len_, data, take);
    buffer_len_ += take;
    data += take;
    length -= take;
    if (buffer_len_ == sizeof(buffer_)) {
      transform(buffer_);
      buffer_len_ = 0;
    }
  }
}

void Sha1::transform(const uint8_t block[64]) {
  uint32_t w[80];
  for (int i = 0; i < 16; ++i) {
    w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
           (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
           (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
           static_cast<uint32_t>(block[i * 4 + 3]);
  }
  for (int i = 16; i < 80; ++i) {
    w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  }

  uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4];
  for (int i = 0; i < 80; ++i) {
    uint32_t f = 0;
    uint32_t k = 0;
    if (i < 20) {
      f = (b & c) | (~b & d);
      k = 0x5A827999u;
    } else if (i < 40) {
      f = b ^ c ^ d;
      k = 0x6ED9EBA1u;
    } else if (i < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8F1BBCDCu;
    } else {
      f = b ^ c ^ d;
      k = 0xCA62C1D6u;
    }
    const uint32_t tmp = rotl32(a, 5) + f + e + k + w[i];
    e = d;
    d = c;
    c = rotl32(b, 30);
    b = a;
    a = tmp;
  }
  h_[0] += a;
  h_[1] += b;
  h_[2] += c;
  h_[3] += d;
  h_[4] += e;
}

std::array<uint8_t, 20> Sha1::final() {
  const uint64_t bit_length = total_ * 8;
  uint8_t padding[72]{};
  padding[0] = 0x80;
  const size_t pad_length =
      (buffer_len_ < 56) ? (56 - buffer_len_) : (120 - buffer_len_);
  update(padding, pad_length);
  uint8_t length[8];
  for (int i = 0; i < 8; ++i) {
    length[7 - i] = static_cast<uint8_t>((bit_length >> (8 * i)) & 0xFF);
  }
  update(length, 8);

  std::array<uint8_t, 20> out{};
  for (int i = 0; i < 5; ++i) {
    for (int j = 0; j < 4; ++j) {
      out[i * 4 + j] = static_cast<uint8_t>((h_[i] >> (24 - 8 * j)) & 0xFF);
    }
  }
  return out;
}

std::string to_hex(const uint8_t* data, size_t length) {
  static const char* digits = "0123456789abcdef";
  std::string out;
  out.reserve(length * 2);
  for (size_t i = 0; i < length; ++i) {
    out.push_back(digits[data[i] >> 4]);
    out.push_back(digits[data[i] & 0x0F]);
  }
  return out;
}

std::string crc32_hex(uint32_t crc) {
  char buffer[9];
  std::snprintf(buffer, sizeof(buffer), "%08x", crc);
  return buffer;
}

StreamHasher::StreamHasher(bool want_md5, bool want_sha1, bool want_alt)
    : want_md5_(want_md5), want_sha1_(want_sha1), want_alt_(want_alt) {}

void StreamHasher::feed_alt(const uint8_t* data, size_t length) {
  if (!header_.present() || length == 0) return;
  alt_crc_.update(data, length);
  if (want_md5_) alt_md5_.update(data, length);
  if (want_sha1_) alt_sha1_.update(data, length);
  alt_size_ += length;
}

void StreamHasher::update(const uint8_t* data, size_t length) {
  if (length == 0) return;
  crc_.update(data, length);
  if (want_md5_) md5_.update(data, length);
  if (want_sha1_) sha1_.update(data, length);
  size_ += length;

  if (!want_alt_) return;

  if (!header_known_) {
    const size_t take = std::min(length, sizeof(probe_) - probe_len_);
    std::memcpy(probe_ + probe_len_, data, take);
    probe_len_ += take;
    data += take;
    length -= take;
    if (probe_len_ == sizeof(probe_)) {
      header_ = detect_header(probe_, probe_len_);
      header_known_ = true;
      if (header_.present() && header_.length < probe_len_) {
        feed_alt(probe_ + header_.length, probe_len_ - header_.length);
      }
    }
    if (length == 0 || !header_known_) return;
  }

  if (header_.present()) feed_alt(data, length);
}

void StreamHasher::finish(FileHashes& out) {
  if (want_alt_ && !header_known_) {
    header_ = detect_header(probe_, probe_len_);
    header_known_ = true;
    if (header_.present() && header_.length < probe_len_) {
      feed_alt(probe_ + header_.length, probe_len_ - header_.length);
    }
  }

  out.crc = crc_.final();
  out.size = size_;
  if (want_md5_) {
    const auto digest = md5_.final();
    out.md5 = to_hex(digest.data(), digest.size());
  }
  if (want_sha1_) {
    const auto digest = sha1_.final();
    out.sha1 = to_hex(digest.data(), digest.size());
  }

  out.header_type = header_.type;
  out.header_len = header_.length;
  out.has_alt = header_.present();
  if (out.has_alt) {
    out.alt_size = alt_size_;
    out.alt_crc = alt_crc_.final();
    if (want_md5_) {
      const auto digest = alt_md5_.final();
      out.alt_md5 = to_hex(digest.data(), digest.size());
    }
    if (want_sha1_) {
      const auto digest = alt_sha1_.final();
      out.alt_sha1 = to_hex(digest.data(), digest.size());
    }
  }
}

void hash_bytes_ex(const uint8_t* data, size_t length, bool want_md5,
                   bool want_sha1, bool want_alt, FileHashes& out) {
  StreamHasher hasher(want_md5, want_sha1, want_alt);
  hasher.update(data, length);
  hasher.finish(out);
}

void hash_bytes(const uint8_t* data, size_t length, bool want_md5,
                bool want_sha1, FileHashes& out) {
  hash_bytes_ex(data, length, want_md5, want_sha1, false, out);
}

bool hash_file_ex(const std::string& path, bool want_md5, bool want_sha1,
                  bool want_alt, FileHashes& out, std::string& error) {
  std::ifstream in(from_utf8(path), std::ios::binary);
  if (!in) {
    error = "Cannot open file: " + path;
    return false;
  }
  StreamHasher hasher(want_md5, want_sha1, want_alt);
  std::vector<char> buffer(1u << 20);
  while (in) {
    in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto got = in.gcount();
    if (got <= 0) break;
    hasher.update(reinterpret_cast<const uint8_t*>(buffer.data()),
                  static_cast<size_t>(got));
  }
  if (in.bad()) {
    error = "Failed to read file: " + path;
    return false;
  }
  hasher.finish(out);
  return true;
}

bool hash_file(const std::string& path, bool want_md5, bool want_sha1,
               FileHashes& out, std::string& error) {
  return hash_file_ex(path, want_md5, want_sha1, false, out, error);
}

}  // namespace dater
