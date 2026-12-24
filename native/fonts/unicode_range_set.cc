// Copyright (C) 2007, 2008, 2011 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/unicode_range_set.cc

#include "mitto/fonts/unicode_range_set.h"

#include <stddef.h>

#include <algorithm>
#include <utility>

#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

UnicodeRangeSet::UnicodeRangeSet(std::vector<UnicodeRange> ranges) {
  std::ranges::sort(ranges, {}, &UnicodeRange::from);
  // Unify overlapping ranges.
  for (const UnicodeRange& range : ranges) {
    if (!ranges_.empty() && ranges_.back().to + 1 >= range.from) {
      ranges_.back().to = std::max(ranges_.back().to, range.to);
    } else {
      ranges_.push_back(range);
    }
  }
}

UnicodeRangeSet::~UnicodeRangeSet() = default;

bool UnicodeRangeSet::Contains(uint32_t character) const {
  if (IsEntireRange()) {
    return true;
  }
  const auto found =
      std::ranges::lower_bound(ranges_, character, {}, &UnicodeRange::to);
  return found != ranges_.end() && found->from <= character;
}

bool UnicodeRangeSet::IntersectsWith(std::u16string_view text) const {
  if (text.empty()) {
    return false;
  }
  if (IsEntireRange()) {
    return true;
  }
  for (size_t i = 0; i < text.size();) {
    UChar32 character;
    U16_NEXT(text, i, text.size(), character);
    if (Contains(static_cast<uint32_t>(character))) {
      return true;
    }
  }
  return false;
}

}  // namespace mitto::fonts
