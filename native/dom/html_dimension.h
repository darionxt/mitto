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
//
// The lengths of HTML's attributes: 5, 5% and 5*.
//
// Upstream: third_party/blink/renderer/core/html/html_dimension.h
// Upstream: third_party/blink/renderer/core/html/html_dimension.cc

#ifndef MITTO_DOM_HTML_DIMENSION_H_
#define MITTO_DOM_HTML_DIMENSION_H_

#include <optional>
#include <string_view>
#include <vector>

namespace mitto {

struct HtmlDimension {
  // kRelative is a number with a `*` after it, which is no valid length.
  enum class Kind { kAbsolute, kPercentage, kRelative };

  bool operator==(const HtmlDimension&) const = default;

  double value = 0;
  Kind kind = Kind::kAbsolute;
};

// ParseDimensionValue(): the rules for parsing dimension values, with Blink's
// deviations.
std::optional<HtmlDimension> ParseDimensionValue(std::u16string_view input);

// ParseListOfDimensions(): the rules for parsing a list of dimensions, with
// commas between them. What is none counts as 0*.
std::vector<HtmlDimension> ParseListOfDimensions(std::u16string_view input);

}  // namespace mitto

#endif  // MITTO_DOM_HTML_DIMENSION_H_
