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

#include "mitto/css/css_unicode_range_value.h"

#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssUnicodeRangeValue::CssUnicodeRangeValue(char32_t from, char32_t to)
    : CssValue(Type::kUnicodeRange), from_(from), to_(to) {}

CssUnicodeRangeValue::~CssUnicodeRangeValue() = default;

std::u16string CssUnicodeRangeValue::CssText() const {
  return base::ASCIIToUTF16(from_ == to_
                                ? base::StringPrintf("U+%X", from_)
                                : base::StringPrintf("U+%X-%X", from_, to_));
}

bool CssUnicodeRangeValue::EqualsSameType(const CssValue& other) const {
  const auto& range = mitto::To<CssUnicodeRangeValue>(other);
  return from_ == range.from_ && to_ == range.to_;
}

}  // namespace mitto
