// Copyright (C) 2008, 2009 Apple Inc. All rights reserved.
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
// A font and the characters that it is for.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_data_for_range_set.h

#ifndef MITTO_FONTS_FONT_DATA_FOR_RANGE_SET_H_
#define MITTO_FONTS_FONT_DATA_FOR_RANGE_SET_H_

#include <stdint.h>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/fonts/unicode_range_set.h"

namespace mitto::fonts {

struct FontDataForRangeSet {
  bool Contains(uint32_t character) const {
    return !range_set || range_set->Contains(character);
  }
  bool IsEntireRange() const {
    return !range_set || range_set->IsEntireRange();
  }
  bool IsPendingCustomFont() const {
    return font_data && font_data->IsLoadingFallback();
  }
  bool IsPendingDataUrlCustomFont() const {
    return font_data && font_data->IsPendingDataUrlCustomFont();
  }

  // Null where there is no font.
  scoped_refptr<const SimpleFontData> font_data;
  // Null for every character.
  scoped_refptr<const UnicodeRangeSet> range_set;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_DATA_FOR_RANGE_SET_H_
