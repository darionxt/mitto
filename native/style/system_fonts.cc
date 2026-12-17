// Copyright (C) 2012 Google Inc.  All rights reserved.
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

#include "mitto/style/system_fonts.h"

#include "mitto/style/font_size_functions.h"

namespace mitto {

SystemFont GetSystemFont(CssValueId system_font_id) {
  // A point is 1/72 of an inch, and a pixel 1/96.
  constexpr float kPixelsPerPoint = 96.0f / 72.0f;
  switch (system_font_id) {
    case CssValueId::kSmallCaption:
    case CssValueId::kMenu:
    case CssValueId::kStatusBar:
      // What Windows has for them as it comes, at any scale.
      return {.family = u"Segoe UI", .size = 12};
    case CssValueId::kWebkitMiniControl:
    case CssValueId::kWebkitSmallControl:
    case CssValueId::kWebkitControl:
      return {.family = u"Arial",
              .size = kDefaultFontSize - 2 * kPixelsPerPoint};
    default:
      return {.family = u"Arial", .size = kDefaultFontSize};
  }
}

}  // namespace mitto
