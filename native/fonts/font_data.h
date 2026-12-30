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
// A font of one of a style's families: one of the Machine's, or the faces that
// the page has for the family.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_data.h

#ifndef MITTO_FONTS_FONT_DATA_H_
#define MITTO_FONTS_FONT_DATA_H_

#include <stdint.h>

#include "base/memory/ref_counted.h"

namespace mitto::fonts {

class SegmentedFontData;
class SimpleFontData;

class FontData : public base::RefCounted<FontData> {
 public:
  FontData() = default;

  FontData(const FontData&) = delete;
  FontData& operator=(const FontData&) = delete;

  // The font for a character, whether or not it has a glyph for it.
  virtual const SimpleFontData& FontDataForCharacter(
      uint32_t character) const = 0;
  virtual bool IsCustomFont() const = 0;
  virtual bool IsLoading() const = 0;
  // Whether this is a temporary font for one of the page's which is not yet
  // loaded.
  virtual bool IsLoadingFallback() const = 0;
  virtual bool ShouldSkipDrawing() const = 0;
  // The number of the first frame from `frame` on in which the page no longer
  // waited for the font. Several faces are asked one after another, so that the
  // page may have waited in it for one of the first ones again.
  virtual uint32_t FrameWithoutWait(uint32_t frame) const = 0;

  // This, if it is the page's faces for a family, and else null.
  virtual const SegmentedFontData* AsSegmented() const;

 protected:
  friend class base::RefCounted<FontData>;

  virtual ~FontData() = default;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_DATA_H_
