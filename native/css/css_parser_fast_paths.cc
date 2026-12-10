// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths.cc

#include "mitto/css/css_parser_fast_paths.h"

#include <math.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <vector>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/numerics/angle_conversions.h"
#include "base/strings/string_util.h"

namespace mitto {

namespace {

using LChar = uint8_t;
using LSpan = base::span<const LChar>;

bool IsHTMLSpace(LChar c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

bool IsAsciiDigit(LChar c) {
  return c >= '0' && c <= '9';
}

// Returns the number of initial characters which form a valid double.
//
// Chrome takes the first 16 characters of a long enough string at once with
// SSE2 or NEON, which stops before a final period that no digit follows
// instead of failing, as the scalar loop does; both are here.
unsigned FindLengthOfValidDouble(LSpan chars) {
  if (chars.size() < 1) {
    return 0;
  }

  bool decimal_mark_seen = false;
  unsigned valid_length = 0;
  if (chars.size() >= 16) {
    std::array<bool, 16> is_decimal;
    std::array<bool, 16> is_mark;
    bool mark_found = false;
    bool all_accepted = true;
    for (size_t i = 0; i < 16; ++i) {
      is_decimal[i] = IsAsciiDigit(chars[i]);
      // Only count the first decimal mark.
      is_mark[i] = chars[i] == '.' && !mark_found;
      mark_found = mark_found || is_mark[i];
      all_accepted = all_accepted && (is_decimal[i] || is_mark[i]);
    }
    if (all_accepted) {
      decimal_mark_seen = mark_found;
      valid_length = 16;
      // Do the rest of the parsing using the scalar loop below.
    } else {
      // Get rid of any stray final period; i.e., one that is not
      // followed by a decimal.
      unsigned accepted = 0;
      while (accepted < 16 &&
             (is_decimal[accepted] || (is_mark[accepted] && accepted + 1 < 16 &&
                                       is_decimal[accepted + 1]))) {
        ++accepted;
      }
      return accepted;
    }
  }

  for (; valid_length < chars.size(); ++valid_length) {
    if (!IsAsciiDigit(chars[valid_length])) {
      if (!decimal_mark_seen && chars[valid_length] == '.') {
        decimal_mark_seen = true;
      } else {
        break;
      }
    }
  }

  if (valid_length > 0 && chars[valid_length - 1] == '.') {
    return 0;
  }

  return valid_length;
}

// If also_accept_whitespace is true: Checks whether `chars[pos]` is the given
// character, _or_ an HTML space.
// Otherwise: Checks whether `chars[pos]` is the given character.
// Returns false if `pos` is out of bounds of the `chars`.
bool ContainsCharAtPos(LSpan chars,
                       int pos,
                       char ch,
                       bool also_accept_whitespace) {
  DCHECK_GE(pos, 0);
  if (pos >= static_cast<int>(chars.size())) {
    return false;
  }
  return chars[pos] == ch ||
         (also_accept_whitespace && IsHTMLSpace(chars[pos]));
}

// Returns the number of characters consumed for parsing a valid double,
// or 0 if the string did not start with a valid double.
//
// NOTE: Digits after the seventh decimal are ignored, potentially leading
// to accuracy issues. (All digits _before_ the decimal points are used.)
//
// With seven characters or more after the decimal mark, Chrome's SSE2 and
// NEON paths sum the decimals as an integer of seven digits and scale it by a
// constant, which rounds otherwise than the scalar division; both are here.
unsigned ParsePositiveDouble(LSpan chars, double& value) {
  unsigned length = FindLengthOfValidDouble(chars);
  if (length == 0) {
    return 0;
  }

  unsigned position = 0;
  double local_value = 0;

  // The consumed characters here are guaranteed to be
  // ASCII digits with or without a decimal mark
  for (; position < length; ++position) {
    if (chars[position] == '.') {
      break;
    }
    local_value = local_value * 10 + (chars[position] - '0');
  }

  if (++position >= length) {
    value = local_value;
    return length;
  }
  constexpr int kMaxDecimals = 7;
  int bytes_left = length - position;
  unsigned num_decimals = bytes_left > kMaxDecimals ? kMaxDecimals : bytes_left;

  if (chars.subspan(position).size() >= 7) {
    // The closest double to 1e-7, rounded _up_ instead of to nearest.
    // We specifically don't want a value _smaller_ than 1e-7, because
    // we have specific midpoints (like 0.1) that we want specific values for
    // after rounding.
    static constexpr double kDiv1e7 = 0.000000100000000000000009;
    uint32_t fraction = 0;
    uint32_t weight = 1000000;
    for (unsigned i = 0; i < num_decimals; ++i) {
      fraction += (chars[position + i] - '0') * weight;
      weight /= 10;
    }
    value = local_value + fraction * kDiv1e7;
    return length;
  }

  // OK, do it the slow, scalar way.
  double fraction = 0;
  double scale = 1;
  for (unsigned i = 0; i < num_decimals; ++i) {
    fraction = fraction * 10 + (chars[position + i] - '0');
    scale *= 10;
  }

  value = local_value + fraction / scale;
  return length;
}

// Parse a float and clamp it upwards to max_value. Optimized for having
// no decimal part. Returns true if the parse was successful (though it
// may not consume the entire `chars`; you'll need to check `chars.empty()`
// yourself if that is the intention).
bool ParseFloatWithMaxValue(LSpan& chars,
                            int max_value,
                            double& value,
                            bool& negative) {
  value = 0.0;
  LSpan current = chars;
  while (!current.empty() && IsHTMLSpace(current.front())) {
    current = current.subspan(1u);
  }
  if (!current.empty() && current.front() == '-') {
    negative = true;
    current = current.subspan(1u);
  } else {
    negative = false;
  }
  if (current.empty() || !IsAsciiDigit(current.front())) {
    return false;
  }
  while (!current.empty() && IsAsciiDigit(current.front())) {
    double new_value = value * 10 + (current.front() - '0');
    current = current.subspan(1u);
    if (new_value >= max_value) {
      // Clamp values at 255 or 100 (depending on the caller).
      value = max_value;
      while (!current.empty() && IsAsciiDigit(current.front())) {
        current = current.subspan(1u);
      }
      break;
    }
    value = new_value;
  }

  if (!current.empty() && current.front() == '.') {
    // We already parsed the integral part, try to parse
    // the fraction part.
    double fractional = 0;
    unsigned num_characters_parsed = ParsePositiveDouble(current, fractional);
    if (num_characters_parsed == 0) {
      return false;
    }
    current = current.subspan(num_characters_parsed);
    value += fractional;
  }
  chars = current;
  return true;
}

enum TerminatorStatus {
  // List elements are delimited with whitespace,
  // e.g., rgb(10 20 30).
  kMustWhitespaceTerminate,

  // List elements are delimited with a given terminator,
  // and any whitespace before it should be skipped over,
  // e.g., rgb(10 , 20,30).
  kMustCharacterTerminate,

  // We are parsing the first element, so we could do either
  // variant -- and when it's an in/out argument, we set it
  // to one of the other values.
  kCouldWhitespaceTerminate,
};

bool SkipToTerminator(LSpan& chars,
                      const char terminator,
                      TerminatorStatus& terminator_status) {
  LSpan current = chars;
  while (!current.empty() && IsHTMLSpace(current.front())) {
    current = current.subspan(1u);
  }

  switch (terminator_status) {
    case kCouldWhitespaceTerminate:
      if (!current.empty() && current.front() == terminator) {
        terminator_status = kMustCharacterTerminate;
        current = current.subspan(1u);
        break;
      }
      terminator_status = kMustWhitespaceTerminate;
      [[fallthrough]];
    case kMustWhitespaceTerminate:
      // We must have skipped over at least one space before finding
      // something else (or the end).
      if (current.data() == chars.data()) {
        return false;
      }
      break;
    case kMustCharacterTerminate:
      // We must have stopped at the given terminator character.
      if (current.empty() || current.front() != terminator) {
        return false;
      }
      current = current.subspan(1u);  // Skip over the terminator.
      break;
  }

  chars = current;
  return true;
}

enum class Expect { kUnknown, kNumber, kPercentage };

bool ParseColorNumberOrPercentage(LSpan& chars,
                                  const char terminator,
                                  TerminatorStatus& terminator_status,
                                  Expect& expect,
                                  int& value) {
  LSpan current = chars;
  double local_value;
  bool negative = false;
  if (!ParseFloatWithMaxValue(current, 255, local_value, negative)) {
    return false;
  }
  if (current.empty()) {
    return false;
  }

  if (expect == Expect::kPercentage && current.front() != '%') {
    return false;
  }
  if (expect == Expect::kNumber && current.front() == '%') {
    return false;
  }

  if (current.front() == '%') {
    expect = Expect::kPercentage;
    local_value = local_value / 100.0 * 255.0;
    // Clamp values at 255 for percentages over 100%
    if (local_value > 255) {
      local_value = 255;
    }
    current = current.subspan(1u);
  } else {
    expect = Expect::kNumber;
  }
  if (!SkipToTerminator(current, terminator, terminator_status)) {
    return false;
  }

  // Clamp negative values at zero.
  value = negative ? 0 : static_cast<int>(lround(local_value));
  chars = current;
  return true;
}

// Parses a percentage (including the % sign), clamps it and converts it to
// 0.0..1.0.
bool ParsePercentage(LSpan& chars,
                     const char terminator,
                     TerminatorStatus& terminator_status,
                     double& value) {
  LSpan current = chars;
  bool negative = false;
  if (!ParseFloatWithMaxValue(current, 100, value, negative)) {
    return false;
  }

  if (current.empty() || current.front() != '%') {
    return false;
  }

  current = current.subspan(1u);
  if (negative) {
    value = 0.0;
  } else {
    value = std::min(value * 0.01, 1.0);
  }

  if (!SkipToTerminator(current, terminator, terminator_status)) {
    return false;
  }
  chars = current;
  return true;
}

bool IsTenthAlpha(LSpan chars) {
  // "0.X"
  if (chars.size() == 3 && chars[0] == '0' && chars[1] == '.' &&
      IsAsciiDigit(chars[2])) {
    return true;
  }

  // ".X"
  if (chars.size() == 2 && chars[0] == '.' && IsAsciiDigit(chars[1])) {
    return true;
  }

  return false;
}

bool ParseAlphaValue(LSpan& chars, const char terminator, int& value) {
  while (!chars.empty() && IsHTMLSpace(chars.front())) {
    chars = chars.subspan(1u);
  }

  bool negative = false;

  if (!chars.empty() && chars.front() == '-') {
    negative = true;
    chars = chars.subspan(1u);
  }

  value = 0;

  size_t length = chars.size();
  if (length < 2) {
    return false;
  }

  if (chars[length - 1] != terminator || !IsAsciiDigit(chars[length - 2])) {
    return false;
  }

  if (chars[0] != '0' && chars[0] != '1' && chars[0] != '.') {
    int double_length = FindLengthOfValidDouble(chars);
    if (double_length > 0 &&
        ContainsCharAtPos(chars, double_length, terminator,
                          /*also_accept_whitespace=*/false)) {
      value = negative ? 0 : 255;
      chars = {};
      return true;
    }
    return false;
  }

  if (length == 2 && chars[0] != '.') {
    value = !negative && chars[0] == '1' ? 255 : 0;
    chars = {};
    return true;
  }

  if (IsTenthAlpha(chars.first(length - 1))) {
    // Fast conversions for 0.1 steps of alpha values between 0.0 and 0.9,
    // where 0.1 alpha is value 26 (25.5 rounded) and so on.
    static const std::array<int, 10> kTenthAlphaValues = {
        0, 26, 51, 77, 102, 128, 153, 179, 204, 230};
    value = negative ? 0 : kTenthAlphaValues[chars[length - 2] - '0'];
    chars = {};
    return true;
  }

  double alpha = 0;
  int dbl_length = ParsePositiveDouble(chars, alpha);
  if (dbl_length == 0 || !ContainsCharAtPos(chars, dbl_length, terminator,
                                            /*also_accept_whitespace=*/false)) {
    return false;
  }
  value = negative ? 0 : static_cast<int>(lround(std::min(alpha, 1.0) * 255.0));
  chars = {};
  return true;
}

bool MatchesLiteral(LSpan chars, std::string_view literal) {
  for (size_t i = 0; i < literal.size(); ++i) {
    if (chars[i] != static_cast<LChar>(literal[i])) {
      return false;
    }
  }
  return true;
}

bool MightBeRGBOrRGBA(LSpan chars) {
  if (chars.size() < 5u) {
    return false;
  }
  return MatchesLiteral(chars, "rgb") &&
         (chars[3] == '(' || (chars[3] == 'a' && chars[4] == '('));
}

bool MightBeHSLOrHSLA(LSpan chars) {
  if (chars.size() < 5u) {
    return false;
  }
  return MatchesLiteral(chars, "hsl") &&
         (chars[3] == '(' || (chars[3] == 'a' && chars[4] == '('));
}

enum class AngleUnit { kNumber, kDegrees, kRadians, kGradians, kTurns };

// Returns the length of the angle, or 0 if the parse failed.
unsigned ParseSimpleAngle(LSpan characters, AngleUnit& unit, double& number) {
  unsigned number_length;
  if (!characters.empty() && characters.front() == '-') {
    number_length = ParsePositiveDouble(characters.subspan(1u), number);
    if (number_length == 0) {
      return number_length;
    }
    ++number_length;
    number = -std::min<double>(number, std::numeric_limits<float>::max());
  } else {
    number_length = ParsePositiveDouble(characters, number);
    if (number_length == 0) {
      return number_length;
    }
    number = std::min<double>(number, std::numeric_limits<float>::max());
  }

  characters = characters.subspan(number_length);
  const size_t length = characters.size();
  if (length >= 3 && (characters[0] | 0x20) == 'd' &&
      (characters[1] | 0x20) == 'e' && (characters[2] | 0x20) == 'g') {
    unit = AngleUnit::kDegrees;
    return number_length + 3;
  } else if (length >= 4 && (characters[0] | 0x20) == 'g' &&
             (characters[1] | 0x20) == 'r' && (characters[2] | 0x20) == 'a' &&
             (characters[3] | 0x20) == 'd') {
    unit = AngleUnit::kGradians;
    return number_length + 4;
  } else if (length >= 3 && (characters[0] | 0x20) == 'r' &&
             (characters[1] | 0x20) == 'a' && (characters[2] | 0x20) == 'd') {
    unit = AngleUnit::kRadians;
    return number_length + 3;
  } else if (length >= 4 && (characters[0] | 0x20) == 't' &&
             (characters[1] | 0x20) == 'u' && (characters[2] | 0x20) == 'r' &&
             (characters[3] | 0x20) == 'n') {
    unit = AngleUnit::kTurns;
    return number_length + 4;
  } else {
    // For hsl(): To be treated as angles (done in the caller).
    unit = AngleUnit::kNumber;
    return number_length;
  }
}

bool FastParseColorInternal(Color& color, LSpan chars) {
  const unsigned length = static_cast<unsigned>(chars.size());
  if (length >= 4 && chars[0] == '#') {
    const LSpan hex = chars.subspan(1u);
    return Color::ParseHexColor(std::u16string(hex.begin(), hex.end()), color);
  }

  // rgb() and rgba() have the same syntax.
  if (MightBeRGBOrRGBA(chars)) {
    LSpan current = chars.subspan((chars[3] == 'a') ? 5u : 4u);
    int red;
    int green;
    int blue;
    int alpha;
    bool should_have_alpha = false;

    TerminatorStatus terminator_status = kCouldWhitespaceTerminate;
    Expect expect = Expect::kUnknown;
    if (!ParseColorNumberOrPercentage(current, ',', terminator_status, expect,
                                      red)) {
      return false;
    }
    if (!ParseColorNumberOrPercentage(current, ',', terminator_status, expect,
                                      green)) {
      return false;
    }

    TerminatorStatus no_whitespace_check = kMustCharacterTerminate;
    if (!ParseColorNumberOrPercentage(current, ',', no_whitespace_check, expect,
                                      blue)) {
      // Might have slash as separator.
      if (ParseColorNumberOrPercentage(current, '/', no_whitespace_check,
                                       expect, blue)) {
        if (terminator_status != kMustWhitespaceTerminate) {
          return false;
        }
        should_have_alpha = true;
      }
      // Might not have alpha.
      else if (!ParseColorNumberOrPercentage(current, ')', no_whitespace_check,
                                             expect, blue)) {
        return false;
      }
    } else {
      if (terminator_status != kMustCharacterTerminate) {
        return false;
      }
      should_have_alpha = true;
    }

    if (should_have_alpha) {
      if (!ParseAlphaValue(current, ')', alpha)) {
        return false;
      }
      color = Color::FromRGBA(red, green, blue, alpha);
    } else {
      if (!current.empty()) {
        return false;
      }
      color = Color::FromRGB(red, green, blue);
    }
    return true;
  }

  // hsl() and hsla() also have the same syntax:
  // https://www.w3.org/TR/css-color-4/#the-hsl-notation
  // Also for legacy reasons, an hsla() function also exists, with an identical
  // grammar and behavior to hsl().

  if (MightBeHSLOrHSLA(chars)) {
    LSpan current = chars.subspan((chars[3] == 'a') ? 5u : 4u);
    bool should_have_alpha = false;

    // Skip any whitespace before the hue.
    while (!current.empty() && IsHTMLSpace(current.front())) {
      current = current.subspan(1u);
    }

    AngleUnit hue_unit = AngleUnit::kNumber;
    double hue;
    unsigned hue_length = ParseSimpleAngle(current, hue_unit, hue);
    if (hue_length == 0) {
      return false;
    }

    switch (hue_unit) {
      case AngleUnit::kNumber:
      case AngleUnit::kDegrees:
        // Unitless numbers are to be treated as degrees.
        break;
      case AngleUnit::kRadians:
        hue = base::RadToDeg(hue);
        break;
      case AngleUnit::kGradians:
        // Grad2deg().
        hue = hue * (360.0 / 400.0);
        break;
      case AngleUnit::kTurns:
        hue *= 360.0;
        break;
    }

    // Deal with wraparound so that we end up in [0, 360],
    // roughly analogous to the code in ParseHSLParameters().
    // Taking these branches should be rare.
    if (hue < 0.0) {
      hue = fmod(hue, 360.0) + 360.0;
    } else if (hue > 360.0) {
      hue = fmod(hue, 360.0);
    }

    current = current.subspan(hue_length);

    TerminatorStatus terminator_status = kCouldWhitespaceTerminate;
    if (!SkipToTerminator(current, ',', terminator_status)) {
      return false;
    }

    // Saturation and lightness must always be percentages.
    double saturation;
    if (!ParsePercentage(current, ',', terminator_status, saturation)) {
      return false;
    }

    TerminatorStatus no_whitespace_check = kMustCharacterTerminate;

    double lightness;
    if (!ParsePercentage(current, ',', no_whitespace_check, lightness)) {
      // Might have slash as separator.
      if (ParsePercentage(current, '/', no_whitespace_check, lightness)) {
        if (terminator_status != kMustWhitespaceTerminate) {
          return false;
        }
        should_have_alpha = true;
      }
      // Might not have alpha.
      else if (!ParsePercentage(current, ')', no_whitespace_check, lightness)) {
        return false;
      }
    } else {
      if (terminator_status != kMustCharacterTerminate) {
        return false;
      }
      should_have_alpha = true;
    }

    if (should_have_alpha) {
      int alpha;
      if (!ParseAlphaValue(current, ')', alpha)) {
        return false;
      }
      if (!current.empty()) {
        return false;
      }
      color =
          Color::FromHSLA(hue, saturation, lightness, alpha * (1.0f / 255.0f));
    } else {
      if (!current.empty()) {
        return false;
      }
      color = Color::FromHSLA(hue, saturation, lightness, 1.0f);
    }
    return true;
  }

  return false;
}

}  // namespace

bool FastPathParseColor(std::u16string_view string, Color& color) {
  // See comment on MaybeParseValue(): only an 8-bit string takes the fast
  // path.
  std::vector<LChar> chars;
  chars.reserve(string.size());
  for (const char16_t c : string) {
    if (c > 0xFF) {
      return false;
    }
    chars.push_back(static_cast<LChar>(c));
  }
  return FastParseColorInternal(color, LSpan(chars));
}

}  // namespace mitto
