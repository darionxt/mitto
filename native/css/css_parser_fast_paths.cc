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
#include <optional>
#include <string>
#include <vector>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "base/numerics/angle_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_color.h"

namespace mitto {

using bindings::RuntimeFeature;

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

bool FastParseColorInternal(Color& color,
                            LSpan chars,
                            const bindings::RuntimeFeatureSet& features,
                            bool quirks_mode) {
  const unsigned length = static_cast<unsigned>(chars.size());
  if (length >= 4 && chars[0] == '#') {
    const LSpan hex = chars.subspan(1u);
    return Color::ParseHexColor(std::u16string(hex.begin(), hex.end()),
                                features, color);
  }

  if (quirks_mode && (length == 3 || length == 6)) {
    if (Color::ParseHexColor(std::u16string(chars.begin(), chars.end()),
                             features, color)) {
      return true;
    }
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

// What a property that takes a length or a percentage alone, as far as the fast
// path is concerned, takes of negative ones.
enum class SimpleLength {
  kNone,
  kNonNegative,
  kAll,
};

SimpleLength SimpleLengthOf(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kBlockSize:
    case CssPropertyId::kInlineSize:
    case CssPropertyId::kMinBlockSize:
    case CssPropertyId::kMinInlineSize:
    case CssPropertyId::kFontSize:
    case CssPropertyId::kHeight:
    case CssPropertyId::kWidth:
    case CssPropertyId::kMinHeight:
    case CssPropertyId::kMinWidth:
    case CssPropertyId::kPaddingBottom:
    case CssPropertyId::kPaddingLeft:
    case CssPropertyId::kPaddingRight:
    case CssPropertyId::kPaddingTop:
    case CssPropertyId::kScrollPaddingBlockEnd:
    case CssPropertyId::kScrollPaddingBlockStart:
    case CssPropertyId::kScrollPaddingBottom:
    case CssPropertyId::kScrollPaddingInlineEnd:
    case CssPropertyId::kScrollPaddingInlineStart:
    case CssPropertyId::kScrollPaddingLeft:
    case CssPropertyId::kScrollPaddingRight:
    case CssPropertyId::kScrollPaddingTop:
    case CssPropertyId::kPaddingBlockEnd:
    case CssPropertyId::kPaddingBlockStart:
    case CssPropertyId::kPaddingInlineEnd:
    case CssPropertyId::kPaddingInlineStart:
    case CssPropertyId::kShapeMargin:
    case CssPropertyId::kR:
    case CssPropertyId::kRx:
    case CssPropertyId::kRy:
      return SimpleLength::kNonNegative;
    case CssPropertyId::kBottom:
    case CssPropertyId::kCx:
    case CssPropertyId::kCy:
    case CssPropertyId::kLeft:
    case CssPropertyId::kMarginBottom:
    case CssPropertyId::kMarginLeft:
    case CssPropertyId::kMarginRight:
    case CssPropertyId::kMarginTop:
    case CssPropertyId::kOffsetDistance:
    case CssPropertyId::kRight:
    case CssPropertyId::kTop:
    case CssPropertyId::kMarginBlockEnd:
    case CssPropertyId::kMarginBlockStart:
    case CssPropertyId::kMarginInlineEnd:
    case CssPropertyId::kMarginInlineStart:
    case CssPropertyId::kX:
    case CssPropertyId::kY:
      return SimpleLength::kAll;
    default:
      return SimpleLength::kNone;
  }
}

// This does not support exponential notation, such as 100e3, so that such
// cases go through the slow path.
bool ParseDoubleWithPrefix(LSpan chars, double& value) {
  while (!chars.empty() && IsHTMLSpace(chars.front())) {
    chars = chars.subspan(1u);
  }
  if (chars.empty()) {
    return false;
  }
  if (chars.front() == '-') {
    chars = chars.subspan(1u);
    double positive;
    if (chars.empty() || ParsePositiveDouble(chars, positive) != chars.size()) {
      return false;
    }
    value = -positive;
    return true;
  }
  return ParsePositiveDouble(chars, value) == chars.size();
}

scoped_refptr<const CssValue> ParseSimpleLengthValue(CssPropertyId property_id,
                                                     LSpan chars,
                                                     CssParserMode mode) {
  const SimpleLength simple_length = SimpleLengthOf(property_id);
  if (simple_length == SimpleLength::kNone) {
    return nullptr;
  }

  CssUnit unit = CssUnit::kNumber;
  if (chars.size() > 2 && (chars[chars.size() - 2] | 0x20) == 'p' &&
      (chars.back() | 0x20) == 'x') {
    chars = chars.first(chars.size() - 2);
    unit = CssUnit::kPixels;
  } else if (chars.size() > 1 && chars.back() == '%') {
    chars = chars.first(chars.size() - 1);
    unit = CssUnit::kPercentage;
  }
  double number;
  if (!ParseDoubleWithPrefix(chars, number)) {
    return nullptr;
  }
  number = std::clamp(number, -double{std::numeric_limits<float>::max()},
                      double{std::numeric_limits<float>::max()});

  if (unit == CssUnit::kNumber) {
    if (mode == CssParserMode::kSvgAttributeMode) {
      unit = CssUnit::kUserUnits;
    } else if (!number) {
      unit = CssUnit::kPixels;
    } else {
      return nullptr;
    }
  }
  if (number < 0 && simple_length != SimpleLength::kAll) {
    return nullptr;
  }
  return CssNumericLiteralValue::Create(number, unit);
}

bool IsColorProperty(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kCaretColor:
    case CssPropertyId::kColor:
    case CssPropertyId::kBackgroundColor:
    case CssPropertyId::kBorderBottomColor:
    case CssPropertyId::kBorderLeftColor:
    case CssPropertyId::kBorderRightColor:
    case CssPropertyId::kBorderTopColor:
    case CssPropertyId::kFill:
    case CssPropertyId::kFloodColor:
    case CssPropertyId::kLightingColor:
    case CssPropertyId::kOutlineColor:
    case CssPropertyId::kStopColor:
    case CssPropertyId::kStroke:
    case CssPropertyId::kBorderBlockEndColor:
    case CssPropertyId::kBorderBlockStartColor:
    case CssPropertyId::kBorderInlineEndColor:
    case CssPropertyId::kBorderInlineStartColor:
    case CssPropertyId::kColumnRuleColor:
    case CssPropertyId::kRowRuleColor:
    case CssPropertyId::kTextEmphasisColor:
    case CssPropertyId::kWebkitTextFillColor:
    case CssPropertyId::kWebkitTextStrokeColor:
    case CssPropertyId::kTextDecorationColor:
    // Their counterparts for visited links.
    case CssPropertyId::kInternalVisitedCaretColor:
    case CssPropertyId::kInternalVisitedColor:
    case CssPropertyId::kInternalVisitedBackgroundColor:
    case CssPropertyId::kInternalVisitedBorderBottomColor:
    case CssPropertyId::kInternalVisitedBorderLeftColor:
    case CssPropertyId::kInternalVisitedBorderRightColor:
    case CssPropertyId::kInternalVisitedBorderTopColor:
    case CssPropertyId::kInternalVisitedFill:
    case CssPropertyId::kInternalVisitedFloodColor:
    case CssPropertyId::kInternalVisitedLightingColor:
    case CssPropertyId::kInternalVisitedOutlineColor:
    case CssPropertyId::kInternalVisitedStopColor:
    case CssPropertyId::kInternalVisitedStroke:
    case CssPropertyId::kInternalVisitedBorderBlockEndColor:
    case CssPropertyId::kInternalVisitedBorderBlockStartColor:
    case CssPropertyId::kInternalVisitedBorderInlineEndColor:
    case CssPropertyId::kInternalVisitedBorderInlineStartColor:
    case CssPropertyId::kInternalVisitedColumnRuleColor:
    case CssPropertyId::kInternalVisitedTextEmphasisColor:
    case CssPropertyId::kInternalVisitedTextDecorationColor:
      return true;
    default:
      return false;
  }
}

// https://quirks.spec.whatwg.org/#the-hashless-hex-color-quirk
bool ColorPropertyAllowsQuirkyColor(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kColor:
    case CssPropertyId::kBackgroundColor:
    case CssPropertyId::kBorderBottomColor:
    case CssPropertyId::kBorderLeftColor:
    case CssPropertyId::kBorderRightColor:
    case CssPropertyId::kBorderTopColor:
      return true;
    default:
      return false;
  }
}

// Takes the characters up to the next `delimiter` off the start of `chars`,
// with it, and returns them, or nullopt if there is none.
std::optional<LSpan> TakeUntil(LSpan& chars, char delimiter) {
  const auto end = std::ranges::find(chars, static_cast<LChar>(delimiter));
  if (end == chars.end()) {
    return std::nullopt;
  }
  const size_t length = static_cast<size_t>(end - chars.begin());
  const LSpan taken = chars.first(length);
  chars = chars.subspan(length + 1);
  return taken;
}

// Each of these takes the arguments of a function off the start of `chars`,
// with the ")" after them, or returns an empty list.
CssValueList::Values ParseTranslateArguments(LSpan& chars, int count) {
  CssValueList::Values values;
  for (int i = 0; i < count; ++i) {
    std::optional<LSpan> argument = TakeUntil(chars, i + 1 < count ? ',' : ')');
    if (!argument) {
      return {};
    }
    const bool has_unit = argument->size() > 2 &&
                          ((*argument)[argument->size() - 2] | 0x20) == 'p' &&
                          (argument->back() | 0x20) == 'x';
    if (has_unit) {
      argument = argument->first(argument->size() - 2);
    }
    double number;
    if (!ParseDoubleWithPrefix(*argument, number) || (number && !has_unit)) {
      return {};
    }
    values.push_back(CssNumericLiteralValue::Create(
        std::clamp(number, -double{std::numeric_limits<float>::max()},
                   double{std::numeric_limits<float>::max()}),
        CssUnit::kPixels));
  }
  return values;
}

CssValueList::Values ParseNumberArguments(LSpan& chars, int count) {
  CssValueList::Values values;
  for (int i = 0; i < count; ++i) {
    const std::optional<LSpan> argument =
        TakeUntil(chars, i + 1 < count ? ',' : ')');
    double number;
    if (!argument || !ParseDoubleWithPrefix(*argument, number)) {
      return {};
    }
    values.push_back(CssNumericLiteralValue::Create(number, CssUnit::kNumber));
  }
  return values;
}

CssValueList::Values ParseRotateArgument(LSpan& chars) {
  const std::optional<LSpan> argument = TakeUntil(chars, ')');
  // Without an angle it is zero here, as in Chrome, whose own variable is never
  // set then and starts as zero in its releases.
  AngleUnit unit = AngleUnit::kNumber;
  double number = 0;
  if (!argument ||
      ParseSimpleAngle(*argument, unit, number) != argument->size() ||
      (unit == AngleUnit::kNumber && number != 0)) {
    return {};
  }
  const auto css_unit = [&] {
    switch (unit) {
      // A zero without a unit.
      case AngleUnit::kNumber:
      case AngleUnit::kDegrees:
        return CssUnit::kDegrees;
      case AngleUnit::kRadians:
        return CssUnit::kRadians;
      case AngleUnit::kGradians:
        return CssUnit::kGradians;
      case AngleUnit::kTurns:
        return CssUnit::kTurns;
    }
  };
  return {CssNumericLiteralValue::Create(number, css_unit())};
}

// The transform function that `chars` starts with, which it takes off them, or
// null for one that has to go through the slow path.
scoped_refptr<const CssValue> ParseSimpleTransformFunction(LSpan& chars) {
  constexpr size_t kShortestTransform = 12;
  if (chars.size() < kShortestTransform) {
    return nullptr;
  }
  CssValueId function;
  CssValueList::Values arguments;
  if (MatchesLiteral(chars, "translate")) {
    int count = 1;
    size_t start = 11;
    const LChar axis = chars[9] | 0x20;
    if (axis >= 'x' && axis <= 'z' && chars[10] == '(') {
      constexpr std::array<CssValueId, 3> kFunctions = {
          CssValueId::kTranslateX, CssValueId::kTranslateY,
          CssValueId::kTranslateZ};
      function = kFunctions[axis - 'x'];
    } else if (chars[9] == '(') {
      function = CssValueId::kTranslate;
      count = 2;
      start = 10;
    } else if (MatchesLiteral(chars.subspan(9u), "3d(")) {
      function = CssValueId::kTranslate3d;
      count = 3;
      start = 12;
    } else {
      return nullptr;
    }
    chars = chars.subspan(start);
    arguments = ParseTranslateArguments(chars, count);
  } else if (MatchesLiteral(chars, "matrix3d(")) {
    function = CssValueId::kMatrix3d;
    chars = chars.subspan(9u);
    arguments = ParseNumberArguments(chars, 16);
  } else if (MatchesLiteral(chars, "scale3d(")) {
    function = CssValueId::kScale3d;
    chars = chars.subspan(8u);
    arguments = ParseNumberArguments(chars, 3);
  } else if (MatchesLiteral(chars, "rotate(")) {
    function = CssValueId::kRotate;
    chars = chars.subspan(7u);
    arguments = ParseRotateArgument(chars);
  } else if (MatchesLiteral(chars, "rotate") && (chars[6] | 0x20) == 'z' &&
             chars[7] == '(') {
    function = CssValueId::kRotateZ;
    chars = chars.subspan(8u);
    arguments = ParseRotateArgument(chars);
  } else {
    return nullptr;
  }
  return arguments.empty() ? nullptr
                           : base::MakeRefCounted<CssFunctionValue>(
                                 function, CssValueList::Separator::kComma,
                                 std::move(arguments));
}

scoped_refptr<const CssValue> ParseSimpleTransform(CssPropertyId property_id,
                                                   LSpan chars) {
  if (property_id != CssPropertyId::kTransform) {
    return nullptr;
  }
  CssValueList::Values functions;
  while (true) {
    while (!chars.empty() && chars.front() == ' ') {
      chars = chars.subspan(1u);
    }
    if (chars.empty()) {
      break;
    }
    scoped_refptr<const CssValue> function =
        ParseSimpleTransformFunction(chars);
    if (!function) {
      return nullptr;
    }
    functions.push_back(std::move(function));
  }
  return functions.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(functions));
}

// `string` in Latin-1, or nothing if it has other characters, which none of the
// fast paths takes.
std::optional<std::vector<LChar>> ToLatin1(std::u16string_view string) {
  std::vector<LChar> chars;
  chars.reserve(string.size());
  for (const char16_t c : string) {
    if (c > 0xFF) {
      return std::nullopt;
    }
    chars.push_back(static_cast<LChar>(c));
  }
  return chars;
}

enum class ParseColorResult {
  kFailure,
  // The string is a color keyword.
  kKeyword,
  // The string is a color.
  kColor,
};

// Blink's ParseColor(): whether `string`, which `chars` holds in Latin-1, is a
// color keyword, which it gives in `out_color_keyword`, or a color, which it
// gives in `out_color`.
ParseColorResult ParseColor(CssPropertyId property_id,
                            std::u16string_view string,
                            LSpan chars,
                            CssParserMode parser_mode,
                            const bindings::RuntimeFeatureSet& features,
                            Color& out_color,
                            CssValueId& out_color_keyword) {
  DCHECK(IsColorProperty(property_id));
  const CssValueId value_id = CssValueIdFromName(string);
  if ((value_id == CssValueId::kAccentcolor ||
       value_id == CssValueId::kAccentcolortext) &&
      !features.IsEnabled(RuntimeFeature::kCSSAccentColorKeyword)) {
    return ParseColorResult::kFailure;
  }
  if (IsColorKeyword(value_id)) {
    if (!IsValueAllowedInMode(value_id, parser_mode)) {
      return ParseColorResult::kFailure;
    }
    out_color_keyword = value_id;
    return ParseColorResult::kKeyword;
  }
  const bool quirks_mode = IsQuirksModeBehavior(parser_mode) &&
                           ColorPropertyAllowsQuirkyColor(property_id);
  return FastParseColorInternal(out_color, chars, features, quirks_mode)
             ? ParseColorResult::kColor
             : ParseColorResult::kFailure;
}

}  // namespace

bool FastPathParseColor(std::u16string_view string,
                        const bindings::RuntimeFeatureSet& features,
                        CssParserMode mode,
                        Color& color) {
  const std::optional<std::vector<LChar>> chars = ToLatin1(string);
  return chars && FastParseColorInternal(color, LSpan(*chars), features,
                                         IsQuirksModeBehavior(mode));
}

scoped_refptr<const CssValue> FastPathParseValue(
    CssPropertyId property_id,
    std::u16string_view string,
    const CssParserContext& context) {
  const std::optional<std::vector<LChar>> chars = ToLatin1(string);
  if (!chars) {
    return nullptr;
  }
  if (scoped_refptr<const CssValue> length =
          ParseSimpleLengthValue(property_id, LSpan(*chars), context.mode())) {
    return length;
  }
  if (IsColorProperty(property_id)) {
    Color color;
    CssValueId color_id;
    switch (ParseColor(property_id, string, LSpan(*chars), context.mode(),
                       context.features(), color, color_id)) {
      case ParseColorResult::kFailure:
        break;
      case ParseColorResult::kKeyword:
        return base::MakeRefCounted<CssIdentifierValue>(color_id);
      case ParseColorResult::kColor:
        return base::MakeRefCounted<CssColor>(color);
    }
  }
  // Blink's ParseKeywordValue() gives what the parser gives for the keywords
  // that FastPathTakesKeyword() takes, so it has no place here.
  return ParseSimpleTransform(property_id, LSpan(*chars));
}

bool FastPathTakesKeyword(CssPropertyId property_id,
                          std::u16string_view string,
                          const bindings::RuntimeFeatureSet& features) {
  if (css_parsing_utils::IsCssWideKeyword(string, features)) {
    const CssProperty& property = CssProperty::Get(property_id);
    return property.IsProperty() && !property.IsShorthand();
  }
  return (IsColorProperty(property_id) ||
          IsHandledByKeywordFastPath(property_id)) &&
         CssValueIdFromName(string) != CssValueId::kInvalid;
}

bool IsHandledByKeywordFastPath(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kAlignmentBaseline:
    case CssPropertyId::kAll:
    case CssPropertyId::kAppearance:
    case CssPropertyId::kMixBlendMode:
    case CssPropertyId::kIsolation:
    case CssPropertyId::kBaselineSource:
    case CssPropertyId::kBlockEllipsis:
    case CssPropertyId::kBorderBottomStyle:
    case CssPropertyId::kBorderCollapse:
    case CssPropertyId::kBorderLeftStyle:
    case CssPropertyId::kBorderRightStyle:
    case CssPropertyId::kBorderTopStyle:
    case CssPropertyId::kBoxDecorationBreak:
    case CssPropertyId::kBoxSizing:
    case CssPropertyId::kBufferedRendering:
    case CssPropertyId::kCaptionSide:
    case CssPropertyId::kCaretAnimation:
    case CssPropertyId::kCaretShape:
    case CssPropertyId::kClear:
    case CssPropertyId::kClipRule:
    case CssPropertyId::kColorInterpolation:
    case CssPropertyId::kColorInterpolationFilters:
    case CssPropertyId::kColorRendering:
    case CssPropertyId::kColumnRuleBreak:
    case CssPropertyId::kColumnRuleVisibilityItems:
    case CssPropertyId::kColumnSpan:
    case CssPropertyId::kContentVisibility:
    case CssPropertyId::kContinue:
    case CssPropertyId::kDirection:
    case CssPropertyId::kDominantBaseline:
    case CssPropertyId::kEmptyCells:
    case CssPropertyId::kFillRule:
    case CssPropertyId::kFloat:
    case CssPropertyId::kFieldSizing:
    case CssPropertyId::kFrameSizing:
    case CssPropertyId::kForcedColorAdjust:
    case CssPropertyId::kRuleOverlap:
    case CssPropertyId::kGridLanesPack:
    case CssPropertyId::kHyphens:
    case CssPropertyId::kImageAnimation:
    case CssPropertyId::kImageRendering:
    case CssPropertyId::kInterpolateSize:
    case CssPropertyId::kListStylePosition:
    case CssPropertyId::kMaskType:
    case CssPropertyId::kMathShift:
    case CssPropertyId::kMathStyle:
    case CssPropertyId::kMaxContentSizing:
    case CssPropertyId::kObjectFit:
    case CssPropertyId::kOutlineStyle:
    case CssPropertyId::kOverflowAnchor:
    case CssPropertyId::kOverflowBlock:
    case CssPropertyId::kOverflowInline:
    case CssPropertyId::kOverflowWrap:
    case CssPropertyId::kOverflowX:
    case CssPropertyId::kOverflowY:
    case CssPropertyId::kBreakAfter:
    case CssPropertyId::kBreakBefore:
    case CssPropertyId::kBreakInside:
    case CssPropertyId::kPageMarginSafety:
    case CssPropertyId::kPageOrientation:
    case CssPropertyId::kPointerEvents:
    case CssPropertyId::kPosition:
    case CssPropertyId::kPositionTryOrder:
    case CssPropertyId::kReadingFlow:
    case CssPropertyId::kResize:
    case CssPropertyId::kRowRuleBreak:
    case CssPropertyId::kRowRuleVisibilityItems:
    case CssPropertyId::kScrollAxisLock:
    case CssPropertyId::kScrollTargetGroup:
    case CssPropertyId::kScrollBehavior:
    case CssPropertyId::kOverscrollBehaviorInline:
    case CssPropertyId::kOverscrollBehaviorBlock:
    case CssPropertyId::kOverscrollBehaviorX:
    case CssPropertyId::kOverscrollBehaviorY:
    case CssPropertyId::kRubyAlign:
    case CssPropertyId::kShapeRendering:
    case CssPropertyId::kSpeak:
    case CssPropertyId::kStrokeLinecap:
    case CssPropertyId::kStrokeLinejoin:
    case CssPropertyId::kTableLayout:
    case CssPropertyId::kTextAlign:
    case CssPropertyId::kTextAlignLast:
    case CssPropertyId::kTextAnchor:
    case CssPropertyId::kTextAutospace:
    case CssPropertyId::kTextCombineUpright:
    case CssPropertyId::kTextDecorationStyle:
    case CssPropertyId::kTextDecorationSkipInk:
    case CssPropertyId::kTextOrientation:
    case CssPropertyId::kWebkitTextOrientation:
    case CssPropertyId::kTextRendering:
    case CssPropertyId::kTextSpacingTrim:
    case CssPropertyId::kUnicodeBidi:
    case CssPropertyId::kVectorEffect:
    case CssPropertyId::kViewTransitionScope:
    case CssPropertyId::kVisibility:
    case CssPropertyId::kAppRegion:
    case CssPropertyId::kWindowDrag:
    case CssPropertyId::kBackfaceVisibility:
    case CssPropertyId::kBorderBlockEndStyle:
    case CssPropertyId::kBorderBlockStartStyle:
    case CssPropertyId::kBorderInlineEndStyle:
    case CssPropertyId::kBorderInlineStartStyle:
    case CssPropertyId::kWebkitBoxAlign:
    case CssPropertyId::kWebkitBoxDecorationBreak:
    case CssPropertyId::kWebkitBoxDirection:
    case CssPropertyId::kWebkitBoxOrient:
    case CssPropertyId::kWebkitBoxPack:
    case CssPropertyId::kColumnFill:
    case CssPropertyId::kColumnWrap:
    case CssPropertyId::kFlexDirection:
    case CssPropertyId::kFontKerning:
    case CssPropertyId::kFontOpticalSizing:
    case CssPropertyId::kFontSynthesisWeight:
    case CssPropertyId::kFontSynthesisStyle:
    case CssPropertyId::kFontSynthesisSmallCaps:
    case CssPropertyId::kFontVariantEmoji:
    case CssPropertyId::kFontVariantPosition:
    case CssPropertyId::kWebkitFontSmoothing:
    case CssPropertyId::kLineBreak:
    case CssPropertyId::kWebkitLineBreak:
    case CssPropertyId::kPrintColorAdjust:
    case CssPropertyId::kWebkitRtlOrdering:
    case CssPropertyId::kWebkitRubyPosition:
    case CssPropertyId::kWebkitTextCombine:
    case CssPropertyId::kWebkitTextSecurity:
    case CssPropertyId::kTextWrapMode:
    case CssPropertyId::kTextWrapStyle:
    case CssPropertyId::kTransformBox:
    case CssPropertyId::kTransformStyle:
    case CssPropertyId::kWebkitUserDrag:
    case CssPropertyId::kWebkitUserModify:
    case CssPropertyId::kUserSelect:
    case CssPropertyId::kWebkitWritingMode:
    case CssPropertyId::kWhiteSpaceCollapse:
    case CssPropertyId::kWordBreak:
    case CssPropertyId::kWritingMode:
    case CssPropertyId::kScrollbarWidth:
    case CssPropertyId::kScrollSnapStop:
    case CssPropertyId::kOriginTrialTestProperty:
    case CssPropertyId::kOverlay:
    case CssPropertyId::kTextBoxTrim:
    case CssPropertyId::kScrollInitialTarget:
    case CssPropertyId::kInteractivity:
    case CssPropertyId::kOverscrollContainerType:
    case CssPropertyId::kInternalOverscrollContainer:
    case CssPropertyId::kInternalUnbounded:
      return true;
    default:
      return false;
  }
}

bool IsValidKeywordPropertyAndValue(CssPropertyId property_id,
                                    CssValueId value_id,
                                    const CssParserContext& context) {
  if (value_id == CssValueId::kInvalid ||
      !IsValueAllowedInMode(value_id, context.mode())) {
    return false;
  }
  const bindings::RuntimeFeatureSet& features = context.features();
  // The ranges go by the order of Blink's css_value_keywords.json5.
  switch (property_id) {
    case CssPropertyId::kAlignmentBaseline:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kAlphabetic ||
             value_id == CssValueId::kBaseline ||
             value_id == CssValueId::kMiddle ||
             value_id == CssValueId::kHanging ||
             (value_id >= CssValueId::kBeforeEdge &&
              value_id <= CssValueId::kMathematical);
    case CssPropertyId::kAll:
      return false;  // Only accepts css-wide keywords
    case CssPropertyId::kBaselineSource:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kFirst ||
             value_id == CssValueId::kLast;
    case CssPropertyId::kBorderCollapse:
      return value_id == CssValueId::kCollapse ||
             value_id == CssValueId::kSeparate;
    case CssPropertyId::kBorderTopStyle:
    case CssPropertyId::kBorderRightStyle:
    case CssPropertyId::kBorderBottomStyle:
    case CssPropertyId::kBorderLeftStyle:
    case CssPropertyId::kBorderBlockEndStyle:
    case CssPropertyId::kBorderBlockStartStyle:
    case CssPropertyId::kBorderInlineEndStyle:
    case CssPropertyId::kBorderInlineStartStyle:
      return IsBorderStyleValue(value_id);
    case CssPropertyId::kBoxSizing:
      return value_id == CssValueId::kBorderBox ||
             value_id == CssValueId::kContentBox;
    case CssPropertyId::kBufferedRendering:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kDynamic ||
             value_id == CssValueId::kStatic;
    case CssPropertyId::kCaptionSide:
      return value_id == CssValueId::kTop || value_id == CssValueId::kBottom;
    case CssPropertyId::kCaretAnimation:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kManual;
    case CssPropertyId::kCaretShape:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kBlock ||
             value_id == CssValueId::kBar ||
             value_id == CssValueId::kUnderscore;
    case CssPropertyId::kClear:
      return value_id == CssValueId::kNone || value_id == CssValueId::kLeft ||
             value_id == CssValueId::kRight || value_id == CssValueId::kBoth ||
             value_id == CssValueId::kInlineStart ||
             value_id == CssValueId::kInlineEnd;
    case CssPropertyId::kClipRule:
    case CssPropertyId::kFillRule:
      return value_id == CssValueId::kNonzero ||
             value_id == CssValueId::kEvenodd;
    case CssPropertyId::kColorInterpolation:
    case CssPropertyId::kColorInterpolationFilters:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kSRGB ||
             value_id == CssValueId::kLinearrgb;
    case CssPropertyId::kColorRendering:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kOptimizespeed ||
             value_id == CssValueId::kOptimizequality;
    case CssPropertyId::kColumnRuleBreak:
    case CssPropertyId::kRowRuleBreak:
      return value_id == CssValueId::kNone || value_id == CssValueId::kNormal ||
             value_id == CssValueId::kIntersection;
    case CssPropertyId::kColumnRuleVisibilityItems:
    case CssPropertyId::kRowRuleVisibilityItems:
      return value_id == CssValueId::kNormal || value_id == CssValueId::kAll ||
             value_id == CssValueId::kAround ||
             value_id == CssValueId::kBetween;
    case CssPropertyId::kColumnSpan:
      return value_id == CssValueId::kAll || value_id == CssValueId::kNone;
    case CssPropertyId::kContentVisibility:
      return value_id == CssValueId::kVisible ||
             value_id == CssValueId::kAuto || value_id == CssValueId::kHidden;
    case CssPropertyId::kDirection:
      return value_id == CssValueId::kLtr || value_id == CssValueId::kRtl;
    case CssPropertyId::kDominantBaseline:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kAlphabetic ||
             value_id == CssValueId::kMiddle ||
             value_id == CssValueId::kHanging ||
             (value_id >= CssValueId::kUseScript &&
              value_id <= CssValueId::kResetSize) ||
             (value_id >= CssValueId::kCentral &&
              value_id <= CssValueId::kMathematical);
    case CssPropertyId::kEmptyCells:
      return value_id == CssValueId::kShow || value_id == CssValueId::kHide;
    case CssPropertyId::kFloat:
      return value_id == CssValueId::kLeft || value_id == CssValueId::kRight ||
             value_id == CssValueId::kInlineStart ||
             value_id == CssValueId::kInlineEnd ||
             value_id == CssValueId::kNone;
    case CssPropertyId::kForcedColorAdjust:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAuto ||
             value_id == CssValueId::kPreserveParentColor;
    case CssPropertyId::kRuleOverlap:
      return value_id == CssValueId::kRowOverColumn ||
             value_id == CssValueId::kColumnOverRow;
    case CssPropertyId::kGridLanesPack:
      return value_id == CssValueId::kNormal || value_id == CssValueId::kDense;
    case CssPropertyId::kImageAnimation:
      return value_id == CssValueId::kRunning ||
             value_id == CssValueId::kPaused ||
             value_id == CssValueId::kNormal ||
             value_id == CssValueId::kStopped;
    case CssPropertyId::kImageRendering:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kWebkitOptimizeContrast ||
             value_id == CssValueId::kPixelated ||
             value_id == CssValueId::kCrispEdges;
    case CssPropertyId::kInterpolateSize:
      return value_id == CssValueId::kNumericOnly ||
             value_id == CssValueId::kAllowKeywords;
    case CssPropertyId::kIsolation:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kIsolate;
    case CssPropertyId::kListStylePosition:
      return value_id == CssValueId::kInside ||
             value_id == CssValueId::kOutside;
    case CssPropertyId::kMaskType:
      return value_id == CssValueId::kLuminance ||
             value_id == CssValueId::kAlpha;
    case CssPropertyId::kMathShift:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kCompact;
    case CssPropertyId::kMathStyle:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kCompact;
    case CssPropertyId::kMaxContentSizing:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kShrinkToFit;
    case CssPropertyId::kObjectFit:
      return value_id == CssValueId::kFill ||
             value_id == CssValueId::kContain ||
             value_id == CssValueId::kCover || value_id == CssValueId::kNone ||
             value_id == CssValueId::kScaleDown;
    case CssPropertyId::kOutlineStyle:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
             (value_id >= CssValueId::kInset &&
              value_id <= CssValueId::kDouble);
    case CssPropertyId::kOverflowAnchor:
      return value_id == CssValueId::kVisible ||
             value_id == CssValueId::kNone || value_id == CssValueId::kAuto;
    case CssPropertyId::kOverflowWrap:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kBreakWord ||
             value_id == CssValueId::kAnywhere;
    case CssPropertyId::kOverflowBlock:
    case CssPropertyId::kOverflowInline:
    case CssPropertyId::kOverflowX:
    case CssPropertyId::kOverflowY:
      return value_id == CssValueId::kVisible ||
             value_id == CssValueId::kHidden ||
             value_id == CssValueId::kScroll || value_id == CssValueId::kAuto ||
             value_id == CssValueId::kOverlay || value_id == CssValueId::kClip;
    case CssPropertyId::kBreakAfter:
    case CssPropertyId::kBreakBefore:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kAvoid ||
             value_id == CssValueId::kAvoidPage ||
             value_id == CssValueId::kPage || value_id == CssValueId::kLeft ||
             value_id == CssValueId::kRight || value_id == CssValueId::kRecto ||
             value_id == CssValueId::kVerso ||
             value_id == CssValueId::kAvoidColumn ||
             value_id == CssValueId::kColumn;
    case CssPropertyId::kBreakInside:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kAvoid ||
             value_id == CssValueId::kAvoidPage ||
             value_id == CssValueId::kAvoidColumn;
    case CssPropertyId::kPageMarginSafety:
      return value_id == CssValueId::kNone || value_id == CssValueId::kClamp ||
             value_id == CssValueId::kAdd;
    case CssPropertyId::kPageOrientation:
      return value_id == CssValueId::kUpright ||
             value_id == CssValueId::kRotateLeft ||
             value_id == CssValueId::kRotateRight;
    case CssPropertyId::kPointerEvents:
      return value_id == CssValueId::kVisible ||
             value_id == CssValueId::kNone || value_id == CssValueId::kAll ||
             value_id == CssValueId::kAuto ||
             (value_id >= CssValueId::kVisiblepainted &&
              value_id <= CssValueId::kBoundingBox);
    case CssPropertyId::kPosition:
      return value_id == CssValueId::kStatic ||
             value_id == CssValueId::kRelative ||
             value_id == CssValueId::kAbsolute ||
             value_id == CssValueId::kFixed || value_id == CssValueId::kSticky;
    case CssPropertyId::kPositionTryOrder:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kMostWidth ||
             value_id == CssValueId::kMostHeight ||
             value_id == CssValueId::kMostBlockSize ||
             value_id == CssValueId::kMostInlineSize;
    case CssPropertyId::kReadingFlow:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kFlexVisual ||
             value_id == CssValueId::kFlexFlow ||
             value_id == CssValueId::kGridRows ||
             value_id == CssValueId::kGridColumns ||
             value_id == CssValueId::kGridOrder ||
             value_id == CssValueId::kSourceOrder;
    case CssPropertyId::kResize:
      return value_id == CssValueId::kNone || value_id == CssValueId::kBoth ||
             value_id == CssValueId::kHorizontal ||
             value_id == CssValueId::kVertical ||
             value_id == CssValueId::kBlock ||
             value_id == CssValueId::kInline ||
             value_id == CssValueId::kInternalTextareaAuto ||
             (features.IsEnabled(RuntimeFeature::kCSSResizeAuto) &&
              value_id == CssValueId::kAuto);
    case CssPropertyId::kScrollAxisLock:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone;
    case CssPropertyId::kScrollTargetGroup:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAuto;
    case CssPropertyId::kScrollBehavior:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kSmooth;
    case CssPropertyId::kScrollInitialTarget:
      return value_id == CssValueId::kNearest || value_id == CssValueId::kNone;
    case CssPropertyId::kShapeRendering:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kOptimizespeed ||
             value_id == CssValueId::kCrispedges ||
             value_id == CssValueId::kGeometricprecision;
    case CssPropertyId::kSpeak:
      return value_id == CssValueId::kNone || value_id == CssValueId::kNormal ||
             value_id == CssValueId::kSpellOut ||
             value_id == CssValueId::kDigits ||
             value_id == CssValueId::kLiteralPunctuation ||
             value_id == CssValueId::kNoPunctuation;
    case CssPropertyId::kStrokeLinejoin:
      return value_id == CssValueId::kMiter || value_id == CssValueId::kRound ||
             value_id == CssValueId::kBevel;
    case CssPropertyId::kStrokeLinecap:
      return value_id == CssValueId::kButt || value_id == CssValueId::kRound ||
             value_id == CssValueId::kSquare;
    case CssPropertyId::kTableLayout:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kFixed;
    case CssPropertyId::kTextAlign:
      if (features.IsEnabled(RuntimeFeature::kCSSTextAlignMatchParent)) {
        return (value_id >= CssValueId::kWebkitAuto &&
                value_id <= CssValueId::kInternalCenter) ||
               value_id == CssValueId::kStart || value_id == CssValueId::kEnd;
      }
      return (value_id >= CssValueId::kWebkitAuto &&
              value_id <= CssValueId::kInternalCenter &&
              value_id != CssValueId::kMatchParent) ||
             value_id == CssValueId::kStart || value_id == CssValueId::kEnd;
    case CssPropertyId::kTextAlignLast:
      if (features.IsEnabled(RuntimeFeature::kCSSTextAlignMatchParent)) {
        return (value_id >= CssValueId::kLeft &&
                value_id <= CssValueId::kMatchParent) ||
               value_id == CssValueId::kStart || value_id == CssValueId::kEnd ||
               value_id == CssValueId::kAuto;
      }
      return (value_id >= CssValueId::kLeft &&
              value_id <= CssValueId::kJustify) ||
             value_id == CssValueId::kStart || value_id == CssValueId::kEnd ||
             value_id == CssValueId::kAuto;
    case CssPropertyId::kTextAnchor:
      return value_id == CssValueId::kStart ||
             value_id == CssValueId::kMiddle || value_id == CssValueId::kEnd;
    case CssPropertyId::kTextCombineUpright:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAll;
    case CssPropertyId::kTextDecorationStyle:
      return value_id == CssValueId::kSolid ||
             value_id == CssValueId::kDouble ||
             value_id == CssValueId::kDotted ||
             value_id == CssValueId::kDashed || value_id == CssValueId::kWavy;
    case CssPropertyId::kTextDecorationSkipInk:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
             (features.IsEnabled(
                  RuntimeFeature::kCSSTextDecorationSkipInkAll) &&
              value_id == CssValueId::kAll);
    case CssPropertyId::kTextOrientation:
      return value_id == CssValueId::kMixed ||
             value_id == CssValueId::kUpright ||
             value_id == CssValueId::kSideways ||
             value_id == CssValueId::kSidewaysRight;
    case CssPropertyId::kWebkitTextOrientation:
      return value_id == CssValueId::kSideways ||
             value_id == CssValueId::kSidewaysRight ||
             value_id == CssValueId::kVerticalRight ||
             value_id == CssValueId::kUpright;
    case CssPropertyId::kOverlay:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAuto;
    case CssPropertyId::kTextRendering:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kOptimizespeed ||
             value_id == CssValueId::kOptimizelegibility ||
             value_id == CssValueId::kGeometricprecision;
    case CssPropertyId::kUnicodeBidi:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kEmbed ||
             value_id == CssValueId::kBidiOverride ||
             value_id == CssValueId::kWebkitIsolate ||
             value_id == CssValueId::kWebkitIsolateOverride ||
             value_id == CssValueId::kWebkitPlaintext ||
             value_id == CssValueId::kIsolate ||
             value_id == CssValueId::kIsolateOverride ||
             value_id == CssValueId::kPlaintext;
    case CssPropertyId::kVectorEffect:
      return value_id == CssValueId::kNone ||
             value_id == CssValueId::kNonScalingStroke;
    case CssPropertyId::kViewTransitionScope:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAll;
    case CssPropertyId::kVisibility:
      return value_id == CssValueId::kVisible ||
             value_id == CssValueId::kHidden ||
             value_id == CssValueId::kCollapse;
    case CssPropertyId::kAppRegion:
      return (value_id >= CssValueId::kDrag &&
              value_id <= CssValueId::kNoDrag) ||
             value_id == CssValueId::kNone;
    case CssPropertyId::kWindowDrag:
      return value_id == CssValueId::kNone || value_id == CssValueId::kMove;
    case CssPropertyId::kAppearance:
      return (value_id == CssValueId::kCheckbox ||
              value_id == CssValueId::kRadio ||
              value_id == CssValueId::kButton ||
              value_id == CssValueId::kListbox ||
              value_id == CssValueId::kInternalMediaControl ||
              value_id == CssValueId::kMenulist ||
              value_id == CssValueId::kMenulistButton ||
              value_id == CssValueId::kMeter ||
              value_id == CssValueId::kProgressBar ||
              value_id == CssValueId::kSearchfield ||
              value_id == CssValueId::kTextfield ||
              value_id == CssValueId::kTextarea ||
              value_id == CssValueId::kBaseSelect) ||
             (features.IsEnabled(RuntimeFeature::kAppearanceBase) &&
              value_id == CssValueId::kBase) ||
             (features.IsEnabled(
                  RuntimeFeature::kNonStandardAppearanceValueSliderVertical) &&
              value_id == CssValueId::kSliderVertical) ||
             value_id == CssValueId::kNone || value_id == CssValueId::kAuto;
    case CssPropertyId::kBackfaceVisibility:
      return value_id == CssValueId::kVisible ||
             value_id == CssValueId::kHidden;
    case CssPropertyId::kMixBlendMode:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kMultiply ||
             value_id == CssValueId::kScreen ||
             value_id == CssValueId::kOverlay ||
             value_id == CssValueId::kDarken ||
             value_id == CssValueId::kLighten ||
             value_id == CssValueId::kColorDodge ||
             value_id == CssValueId::kColorBurn ||
             value_id == CssValueId::kHardLight ||
             value_id == CssValueId::kSoftLight ||
             value_id == CssValueId::kDifference ||
             value_id == CssValueId::kExclusion ||
             value_id == CssValueId::kHue ||
             value_id == CssValueId::kSaturation ||
             value_id == CssValueId::kColor ||
             value_id == CssValueId::kLuminosity ||
             value_id == CssValueId::kPlusLighter;
    case CssPropertyId::kWebkitBoxAlign:
      return value_id == CssValueId::kStretch ||
             value_id == CssValueId::kStart || value_id == CssValueId::kEnd ||
             value_id == CssValueId::kCenter ||
             value_id == CssValueId::kBaseline;
    case CssPropertyId::kBoxDecorationBreak:
    case CssPropertyId::kWebkitBoxDecorationBreak:
      return value_id == CssValueId::kClone || value_id == CssValueId::kSlice;
    case CssPropertyId::kWebkitBoxDirection:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kReverse;
    case CssPropertyId::kWebkitBoxOrient:
      return value_id == CssValueId::kHorizontal ||
             value_id == CssValueId::kVertical ||
             value_id == CssValueId::kInlineAxis ||
             value_id == CssValueId::kBlockAxis;
    case CssPropertyId::kWebkitBoxPack:
      return value_id == CssValueId::kStart || value_id == CssValueId::kEnd ||
             value_id == CssValueId::kCenter ||
             value_id == CssValueId::kJustify;
    case CssPropertyId::kColumnFill:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kBalance;
    case CssPropertyId::kColumnWrap:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kWrap ||
             value_id == CssValueId::kNowrap;
    case CssPropertyId::kFlexDirection:
      return value_id == CssValueId::kRow ||
             value_id == CssValueId::kRowReverse ||
             value_id == CssValueId::kColumn ||
             value_id == CssValueId::kColumnReverse;
    case CssPropertyId::kFieldSizing:
      return value_id == CssValueId::kFixed || value_id == CssValueId::kContent;
    case CssPropertyId::kFrameSizing:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kContentWidth ||
             value_id == CssValueId::kContentHeight ||
             value_id == CssValueId::kContentInlineSize ||
             value_id == CssValueId::kContentBlockSize;
    case CssPropertyId::kHyphens:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
             value_id == CssValueId::kManual;
    case CssPropertyId::kFontKerning:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNormal ||
             value_id == CssValueId::kNone;
    case CssPropertyId::kFontOpticalSizing:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone;
    case CssPropertyId::kFontSynthesisWeight:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone;
    case CssPropertyId::kFontSynthesisStyle:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone;
    case CssPropertyId::kFontSynthesisSmallCaps:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone;
    case CssPropertyId::kWebkitFontSmoothing:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
             value_id == CssValueId::kAntialiased ||
             value_id == CssValueId::kSubpixelAntialiased;
    case CssPropertyId::kFontVariantPosition:
      return value_id == CssValueId::kNormal || value_id == CssValueId::kSub ||
             value_id == CssValueId::kSuper;
    case CssPropertyId::kFontVariantEmoji:
      return value_id == CssValueId::kNormal || value_id == CssValueId::kText ||
             value_id == CssValueId::kEmoji || value_id == CssValueId::kUnicode;
    case CssPropertyId::kLineBreak:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kLoose ||
             value_id == CssValueId::kNormal ||
             value_id == CssValueId::kStrict ||
             value_id == CssValueId::kAnywhere;
    case CssPropertyId::kWebkitLineBreak:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kLoose ||
             value_id == CssValueId::kNormal ||
             value_id == CssValueId::kStrict ||
             value_id == CssValueId::kAfterWhiteSpace;
    case CssPropertyId::kPrintColorAdjust:
      return value_id == CssValueId::kExact || value_id == CssValueId::kEconomy;
    case CssPropertyId::kWebkitRtlOrdering:
      return value_id == CssValueId::kLogical ||
             value_id == CssValueId::kVisual;
    case CssPropertyId::kRubyAlign:
      return value_id == CssValueId::kSpaceAround ||
             value_id == CssValueId::kStart ||
             value_id == CssValueId::kCenter ||
             value_id == CssValueId::kSpaceBetween;
    case CssPropertyId::kWebkitRubyPosition:
      return value_id == CssValueId::kBefore || value_id == CssValueId::kAfter;
    case CssPropertyId::kTextAutospace:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kNoAutospace;
    case CssPropertyId::kTextSpacingTrim:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kTrimStart ||
             value_id == CssValueId::kSpaceAll ||
             value_id == CssValueId::kSpaceFirst;
    case CssPropertyId::kWebkitTextCombine:
      return value_id == CssValueId::kNone ||
             value_id == CssValueId::kHorizontal;
    case CssPropertyId::kWebkitTextSecurity:
      return value_id == CssValueId::kDisc || value_id == CssValueId::kCircle ||
             value_id == CssValueId::kSquare || value_id == CssValueId::kNone;
    case CssPropertyId::kTextWrapMode:
      return value_id == CssValueId::kWrap || value_id == CssValueId::kNowrap;
    case CssPropertyId::kTextWrapStyle:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kBalance ||
             value_id == CssValueId::kPretty || value_id == CssValueId::kStable;
    case CssPropertyId::kTransformBox:
      return value_id == CssValueId::kContentBox ||
             value_id == CssValueId::kBorderBox ||
             value_id == CssValueId::kStrokeBox ||
             value_id == CssValueId::kFillBox ||
             value_id == CssValueId::kViewBox;
    case CssPropertyId::kTransformStyle:
      return value_id == CssValueId::kFlat ||
             value_id == CssValueId::kPreserve3d;
    case CssPropertyId::kWebkitUserDrag:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
             value_id == CssValueId::kElement;
    case CssPropertyId::kWebkitUserModify:
      return value_id == CssValueId::kReadOnly ||
             value_id == CssValueId::kReadWrite ||
             value_id == CssValueId::kReadWritePlaintextOnly;
    case CssPropertyId::kUserSelect:
      if (!features.IsEnabled(RuntimeFeature::kCSSUserSelectContain)) {
        return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
               value_id == CssValueId::kText || value_id == CssValueId::kAll;
      }
      return value_id == CssValueId::kAuto || value_id == CssValueId::kNone ||
             value_id == CssValueId::kText || value_id == CssValueId::kAll ||
             value_id == CssValueId::kContain;
    case CssPropertyId::kWebkitWritingMode:
      return value_id >= CssValueId::kHorizontalTb &&
             value_id <= CssValueId::kVerticalLr;
    case CssPropertyId::kWritingMode:
      return value_id == CssValueId::kHorizontalTb ||
             value_id == CssValueId::kVerticalRl ||
             value_id == CssValueId::kVerticalLr ||
             value_id == CssValueId::kSidewaysRl ||
             value_id == CssValueId::kSidewaysLr ||
             value_id == CssValueId::kLrTb || value_id == CssValueId::kRlTb ||
             value_id == CssValueId::kTbRl || value_id == CssValueId::kLr ||
             value_id == CssValueId::kRl || value_id == CssValueId::kTb;
    case CssPropertyId::kWhiteSpaceCollapse:
      return value_id == CssValueId::kCollapse ||
             value_id == CssValueId::kPreserve ||
             value_id == CssValueId::kPreserveBreaks ||
             value_id == CssValueId::kBreakSpaces;
    case CssPropertyId::kWordBreak:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kBreakAll ||
             value_id == CssValueId::kKeepAll ||
             value_id == CssValueId::kBreakWord ||
             value_id == CssValueId::kAutoPhrase;
    case CssPropertyId::kScrollbarWidth:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kThin ||
             value_id == CssValueId::kNone;
    case CssPropertyId::kScrollSnapStop:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kAlways ||
             (value_id == CssValueId::kBefore &&
              features.IsEnabled(RuntimeFeature::kCSSScrollSnapStopBefore));
    case CssPropertyId::kOverscrollBehaviorInline:
    case CssPropertyId::kOverscrollBehaviorBlock:
    case CssPropertyId::kOverscrollBehaviorX:
    case CssPropertyId::kOverscrollBehaviorY:
      return value_id == CssValueId::kAuto ||
             value_id == CssValueId::kContain ||
             value_id == CssValueId::kNone || value_id == CssValueId::kChain;
    case CssPropertyId::kOriginTrialTestProperty:
      return value_id == CssValueId::kNormal || value_id == CssValueId::kNone;
    case CssPropertyId::kTextBoxTrim:
      return value_id == CssValueId::kNone ||
             value_id == CssValueId::kTrimStart ||
             value_id == CssValueId::kTrimEnd ||
             value_id == CssValueId::kTrimBoth;
    case CssPropertyId::kInteractivity:
      return value_id == CssValueId::kAuto || value_id == CssValueId::kInert;
    case CssPropertyId::kContinue:
      return value_id == CssValueId::kNormal ||
             value_id == CssValueId::kCollapse ||
             value_id == CssValueId::kWebkitLegacy;
    case CssPropertyId::kBlockEllipsis:
      return value_id == CssValueId::kEllipsis ||
             value_id == CssValueId::kNoEllipsis;
    case CssPropertyId::kOverscrollContainerType:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAuto ||
             value_id == CssValueId::kPush || value_id == CssValueId::kOverlay;
    case CssPropertyId::kInternalOverscrollContainer:
      return value_id == CssValueId::kNone || value_id == CssValueId::kAuto;
    case CssPropertyId::kInternalUnbounded:
      return value_id == CssValueId::kNone || value_id == CssValueId::kActive;
    default:
      NOTREACHED();
  }
}

bool IsBorderStyleValue(CssValueId value_id) {
  return value_id >= CssValueId::kNone && value_id <= CssValueId::kDouble;
}

bool IsValidSystemFont(CssValueId value_id) {
  return value_id >= CssValueId::kCaption && value_id <= CssValueId::kStatusBar;
}

}  // namespace mitto
