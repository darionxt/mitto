// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (c) 2012 Google Inc. All rights reserved.
// Copyright (C) 2013 BlackBerry Limited. All rights reserved.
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
// Measures text without HarfBuzz, which the Runtime does not hold yet: each
// character's glyph, the face's ligatures, single substitutions and kerning,
// and the widths of emoji sequences. Scripts whose letters change by their
// neighbours, such as Arabic, Thai and Devanagari, come out unshaped.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_iterator.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_shaper.cc

#ifndef MITTO_FONTS_STAND_IN_SHAPER_H_
#define MITTO_FONTS_STAND_IN_SHAPER_H_

#include <string_view>

#include "mitto/fonts/shape_result.h"

namespace mitto::fonts {

class Font;
class FontCache;

ShapeResult ShapeWithoutHarfBuzz(FontCache& cache,
                                 const Font& font,
                                 std::u16string_view text);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_STAND_IN_SHAPER_H_
