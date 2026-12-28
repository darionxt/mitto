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
// The faces that a page has for a family and a style, each for some characters.
//
// Upstream: third_party/blink/renderer/platform/fonts/segmented_font_data.h

#ifndef MITTO_FONTS_SEGMENTED_FONT_DATA_H_
#define MITTO_FONTS_SEGMENTED_FONT_DATA_H_

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_data.h"
#include "mitto/fonts/font_data_for_range_set.h"

namespace mitto::fonts {

class SegmentedFontData : public FontData {
 public:
  SegmentedFontData();

  // The first that is added is the first that text tries. `font_data` is not
  // null, and no range set means every character. A family has one face at
  // least.
  void AppendFace(scoped_refptr<const SimpleFontData> font_data,
                  scoped_refptr<const UnicodeRangeSet> range_set);

  size_t NumFaces() const { return faces_.size(); }
  const FontDataForRangeSet& FaceAt(size_t index) const {
    return faces_[index];
  }
  bool ContainsCharacter(uint32_t character) const;

  // FontData:
  const SimpleFontData& FontDataForCharacter(uint32_t character) const override;
  bool IsCustomFont() const override;
  bool IsLoading() const override;
  bool IsLoadingFallback() const override;
  bool ShouldSkipDrawing() const override;
  uint32_t FrameWithoutWait(uint32_t frame) const override;
  const SegmentedFontData* AsSegmented() const override;

 private:
  ~SegmentedFontData() override;

  std::vector<FontDataForRangeSet> faces_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SEGMENTED_FONT_DATA_H_
