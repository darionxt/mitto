// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2013 Google, Inc. All rights reserved.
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
//
// Upstream: third_party/blink/renderer/platform/fonts/alternate_font_family.h

#ifndef MITTO_FONTS_ALTERNATE_FONT_FAMILY_H_
#define MITTO_FONTS_ALTERNATE_FONT_FAMILY_H_

#include <string_view>

namespace mitto::fonts {

// The family that Chrome on Windows takes instead of one that was a bitmap
// font, or `family` itself. The names are folded.
inline std::string_view AdjustFamilyNameToAvoidUnsupportedFonts(
    std::string_view family) {
  // On Windows, 'Courier New' (truetype font) is always present and
  // 'Courier' is a bitmap font.
  if (family == "courier") {
    return "courier new";
  }
  // Alias 'MS Sans Serif' (bitmap font) -> 'Microsoft Sans Serif'
  // (truetype font).
  if (family == "ms sans serif") {
    return "microsoft sans serif";
  }
  // Alias 'MS Serif' (bitmap) -> 'Times New Roman' (truetype font).
  // Alias 'Times' -> 'Times New Roman' (truetype font).
  // There's no 'Microsoft Sans Serif-equivalent' for Serif.
  if (family == "ms serif" || family == "times") {
    return "times new roman";
  }
  return family;
}

// The family that Chrome takes for one that the Machine lacks, or an empty name
// if it knows none.
inline std::string_view AlternateFamilyName(std::string_view family) {
  // Alias Courier -> Courier New
  if (family == "courier") {
    return "courier new";
  }
  // Alias Times and Times New Roman.
  if (family == "times") {
    return "times new roman";
  }
  if (family == "times new roman") {
    return "times";
  }
  // Alias Arial and Helvetica
  if (family == "arial") {
    return "helvetica";
  }
  if (family == "helvetica") {
    return "arial";
  }
  return {};
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_ALTERNATE_FONT_FAMILY_H_
