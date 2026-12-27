// Copyright (C) 2007 Apple Inc.  All rights reserved.
// Copyright (C) 2008 Tony Chang <idealisms@gmail.com>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/smart_replace.h"

#include <algorithm>
#include <string_view>

#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto {
namespace {

struct CodePointRange {
  UChar32 first;
  UChar32 last;
};

constexpr CodePointRange kCjkRanges[] = {
    // Hangul Jamo.
    {0x1100, 0x1100 + 256},
    // CJK & Kangxi Radicals.
    {0x2E80, 0x2E80 + 352},
    // Ideograph Descriptions, CJK Symbols, Hiragana, Katakana, Bopomofo, Hangul
    // Compatibility Jamo, Kanbun, & Bopomofo Ext.
    {0x2FF0, 0x2FF0 + 464},
    // Enclosed CJK, CJK Ideographs (Uni Han & Ext A), & Yi.
    {0x3200, 0x3200 + 29392},
    // Hangul Syllables.
    {0xAC00, 0xAC00 + 11183},
    // CJK Compatibility Ideographs.
    {0xF900, 0xF900 + 352},
    // CJK Compatibility From.
    {0xFE30, 0xFE30 + 32},
    // Half/Full Width Form.
    {0xFF00, 0xFF00 + 240},
    // CJK Ideograph Exntension B.
    {0x20000, 0x20000 + 0xA6D7},
    // CJK Compatibility Ideographs.
    {0x2F800, 0x2F800 + 0x021E},
};

constexpr std::u16string_view kBeforeWord = u"([\"'#$/-`{";
constexpr std::u16string_view kBehindWord = u")].,;:?'!\"%*-/}";

bool IsOneOf(UChar32 character, std::u16string_view characters) {
  return character < 0x80 &&
         characters.find(static_cast<char16_t>(character)) !=
             std::u16string_view::npos;
}

}  // namespace

bool IsCharacterSmartReplaceExempt(UChar32 character,
                                   bool is_previous_character) {
  if (u_hasBinaryProperty(character, UCHAR_WHITE_SPACE) ||
      std::ranges::any_of(kCjkRanges, [character](const CodePointRange& range) {
        return range.first <= character && character <= range.last;
      })) {
    return true;
  }
  return is_previous_character ? IsOneOf(character, kBeforeWord)
                               : IsOneOf(character, kBehindWord) ||
                                     (U_GET_GC_MASK(character) & U_GC_P_MASK);
}

}  // namespace mitto
