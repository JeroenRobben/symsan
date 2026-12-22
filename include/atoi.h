// How a solver writes a number back into the input.
//
// atoi, strtol and sscanf fields are modelled as a fresh value (see fatoi in
// dfsan.h).  The solver finds the value, and the text in the input has to be
// replaced by one that parses to it.  All solvers do that here.
#pragma once

#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <tuple>

#include "dfsan/dfsan.h" // FATOI_NO_NULL / FATOI_BASE_MASK

namespace symsan {

// The text for a number that replaces one of `old_len` characters, in front of the
// character `next`.  `value` holds its low `bits` bits, and `base` is op1 of the
// fatoi label.
static inline std::string format_number(uint64_t value, uint32_t bits,
                                        uint32_t base, size_t old_len,
                                        uint8_t next) {
  bool no_null = (base & FATOI_NO_NULL) != 0;
  bool is_unsigned = (base & FATOI_UNSIGNED) != 0;
  base &= FATOI_BASE_MASK;
  if (bits < 64) value &= (1ULL << bits) - 1;
  // strtol(.., 0) and %i accept any prefix, and a number without one is decimal
  bool any_base = base < 2 || base > 36;
  if (any_base) base = 10;
  bool negative = !is_unsigned && ((value >> (bits - 1)) & 1);
  if (negative) {
    value = 0 - value;
    if (bits < 64) value &= (1ULL << bits) - 1;
  }
  auto digits = [value](uint32_t base) {
    std::string text;
    uint64_t rest = value;
    do {
      text.push_back("0123456789abcdefghijklmnopqrstuvwxyz"[rest % base]);
      rest /= base;
    } while (rest != 0);
    std::reverse(text.begin(), text.end());
    return text;
  };
  std::string sign = negative ? "-" : "";
  std::string text = digits(base);
  if (sign.size() + text.size() < old_len) {
    if (!no_null) return sign + text + '\0';
    // A field of fixed width can be followed by a digit, which would become part
    // of a shorter number.  Fill it up with zeros.  If any prefix is accepted,
    // these make it an octal number (FIXME: which can be too long).
    if (base <= 10 ? isdigit(next) : isxdigit(next)) {
      std::string padded = any_base ? digits(8) : text;
      if (sign.size() + padded.size() < old_len)
        text = std::string(old_len - sign.size() - padded.size(), '0') + padded;
    }
  }
  return sign + text;
}

// Replace the `old_len` characters at `offset` with `text`, and move what comes
// after them.  A shorter text with a NUL already ends there, so nothing moves and
// a record of fixed width stays intact.  `buf` needs room for the longer input.
static inline void replace_number(uint8_t *buf, size_t &size, size_t offset,
                                  size_t old_len, const std::string &text) {
  if (offset > size) return;
  old_len = std::min(old_len, size - offset);
  if (!text.empty() && text.back() == '\0' && text.size() <= old_len)
    old_len = text.size();
  memmove(buf + offset + text.size(), buf + offset + old_len,
          size - offset - old_len);
  memcpy(buf + offset, text.data(), text.size());
  size = size - old_len + text.size();
}

// Write all numbers of a solved RGD task.  There, a number is a run of fake input
// bytes, whose values are in `solution`; `info` maps the offset of a number to
// the size of its value, its base and the length of its text (see task.h).
template <typename AtoiInfo, typename Solution>
static inline void write_numbers(const AtoiInfo &info, const Solution &solution,
                                 const uint8_t *in_buf, size_t in_size,
                                 uint8_t *out_buf, size_t &out_size) {
  // last one first: a longer or shorter text moves what comes after it
  std::map<size_t, typename AtoiInfo::mapped_type, std::greater<size_t>> numbers(
      info.begin(), info.end());
  // the fake bytes were written like real ones, and can overlap the next number
  for (auto const &[offset, number] : numbers) {
    if (offset < in_size)
      memcpy(out_buf + offset, in_buf + offset,
             std::min<size_t>(std::get<0>(number), in_size - offset));
  }
  for (auto const &[offset, number] : numbers) {
    auto const &[bytes, base, old_len] = number;
    if (offset > in_size) continue;
    uint64_t value = 0;
    for (uint32_t i = 0; i < bytes; ++i) {
      auto itr = solution.find(offset + i);
      if (itr != solution.end()) value |= (uint64_t)itr->second << (8 * i);
    }
    replace_number(out_buf, out_size, offset, old_len,
                   format_number(value, bytes * 8, base, old_len,
                                 offset + old_len < in_size ?
                                 in_buf[offset + old_len] : 0));
  }
}

} // namespace symsan
