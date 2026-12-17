// Copyright (C) 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// A range of code points of unicode-range.
//
// Upstream: third_party/blink/renderer/core/css/css_unicode_range_value.h
// Upstream: third_party/blink/renderer/core/css/css_unicode_range_value.cc

#ifndef MITTO_CSS_CSS_UNICODE_RANGE_VALUE_H_
#define MITTO_CSS_CSS_UNICODE_RANGE_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"

namespace mitto {

class CssUnicodeRangeValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kUnicodeRange;
  }

  // From `from` to `to`, both included.
  CssUnicodeRangeValue(char32_t from, char32_t to);

  char32_t From() const { return from_; }
  char32_t To() const { return to_; }

  std::u16string CssText() const override;

 private:
  ~CssUnicodeRangeValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const char32_t from_;
  const char32_t to_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_UNICODE_RANGE_VALUE_H_
