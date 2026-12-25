// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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
// The characters that a face of a page's is for, as `unicode-range` says.
//
// Upstream: third_party/blink/renderer/platform/fonts/unicode_range_set.h

#ifndef MITTO_FONTS_UNICODE_RANGE_SET_H_
#define MITTO_FONTS_UNICODE_RANGE_SET_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/memory/ref_counted.h"

namespace mitto::fonts {

// The characters from `from` to `to`, both of them with it.
struct UnicodeRange {
  bool operator==(const UnicodeRange&) const = default;

  uint32_t from = 0;
  uint32_t to = 0;
};

class UnicodeRangeSet : public base::RefCounted<UnicodeRangeSet> {
 public:
  // In any order. No range at all means every character.
  explicit UnicodeRangeSet(std::vector<UnicodeRange> ranges);

  UnicodeRangeSet(const UnicodeRangeSet&) = delete;
  UnicodeRangeSet& operator=(const UnicodeRangeSet&) = delete;

  bool operator==(const UnicodeRangeSet& other) const {
    return ranges_ == other.ranges_;
  }

  bool Contains(uint32_t character) const;
  bool IntersectsWith(std::u16string_view text) const;
  bool IsEntireRange() const { return ranges_.empty(); }

  // In order, and none of them touches the next.
  const std::vector<UnicodeRange>& ranges() const { return ranges_; }

 private:
  friend class base::RefCounted<UnicodeRangeSet>;

  ~UnicodeRangeSet();

  std::vector<UnicodeRange> ranges_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_UNICODE_RANGE_SET_H_
