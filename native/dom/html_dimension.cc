// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_dimension.h"

#include <math.h>
#include <stddef.h>

#include <string>

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/html_parser_idioms.h"

namespace mitto {

namespace {

// IsAsciiSpace(), which takes a vertical tab too.
bool IsAsciiSpace(char16_t c) {
  return c == u' ' || (c >= u'\t' && c <= u'\r');
}

// One of ParseListOfDimensions().
HtmlDimension ParseDimension(std::u16string_view input) {
  constexpr HtmlDimension kNone{.value = 0,
                                .kind = HtmlDimension::Kind::kRelative};
  size_t position = 0;
  while (position < input.size() && IsAsciiSpace(input[position])) {
    ++position;
  }
  if (position == input.size()) {
    return kNone;
  }
  const size_t digits_start = position;
  while (position < input.size() && base::IsAsciiDigit(input[position])) {
    ++position;
  }

  HtmlDimension dimension;
  if (position > digits_start) {
    unsigned integer = 0;
    if (!base::StringToUint(input.substr(digits_start, position - digits_start),
                            &integer)) {
      return kNone;
    }
    dimension.value = integer;
    if (position < input.size() && input[position] == u'.') {
      ++position;
      // Spaces between the digits of the fraction don't end it.
      std::u16string digits;
      while (position < input.size() && (base::IsAsciiDigit(input[position]) ||
                                         IsAsciiSpace(input[position]))) {
        if (base::IsAsciiDigit(input[position])) {
          digits.push_back(input[position]);
        }
        ++position;
      }
      if (!digits.empty()) {
        unsigned fraction = 0;
        if (!base::StringToUint(digits, &fraction)) {
          return kNone;
        }
        dimension.value +=
            fraction / pow(10., static_cast<double>(digits.size()));
      }
    }
  }

  while (position < input.size() && IsAsciiSpace(input[position])) {
    ++position;
  }
  if (position < input.size()) {
    if (input[position] == u'*') {
      dimension.kind = HtmlDimension::Kind::kRelative;
    } else if (input[position] == u'%') {
      dimension.kind = HtmlDimension::Kind::kPercentage;
    }
  }
  return dimension;
}

}  // namespace

std::optional<HtmlDimension> ParseDimensionValue(std::u16string_view input) {
  size_t current = 0;
  while (current < input.size() && IsHTMLSpace(input[current])) {
    ++current;
  }
  const size_t number_start = current;
  if (current >= input.size() || !base::IsAsciiDigit(input[current])) {
    return std::nullopt;
  }
  while (current < input.size() && base::IsAsciiDigit(input[current])) {
    ++current;
  }
  if (current < input.size() && input[current] == '.') {
    ++current;
    while (current < input.size() && base::IsAsciiDigit(input[current])) {
      ++current;
    }
  }
  double value = 0;
  if (!base::StringToDouble(
          base::UTF16ToUTF8(input.substr(number_start, current - number_start)),
          &value)) {
    // "1." does not convert, though Blink's CharactersToDouble() takes it.
    if (!base::StringToDouble(base::UTF16ToUTF8(input.substr(
                                  number_start, current - number_start - 1)),
                              &value)) {
      return std::nullopt;
    }
  }
  HtmlDimension dimension;
  dimension.value = value;
  if (current < input.size()) {
    if (input[current] == '%') {
      dimension.kind = HtmlDimension::Kind::kPercentage;
    } else if (input[current] == '*') {
      dimension.kind = HtmlDimension::Kind::kRelative;
    }
  }
  return dimension;
}

std::vector<HtmlDimension> ParseListOfDimensions(std::u16string_view input) {
  if (input.ends_with(u',')) {
    input.remove_suffix(1);
  }
  std::vector<HtmlDimension> dimensions;
  if (input.empty()) {
    return dimensions;
  }
  for (size_t comma = input.find(u','); comma != std::u16string_view::npos;
       comma = input.find(u',')) {
    dimensions.push_back(ParseDimension(input.substr(0, comma)));
    input.remove_prefix(comma + 1);
  }
  dimensions.push_back(ParseDimension(input));
  return dimensions;
}

}  // namespace mitto
