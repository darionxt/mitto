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
// Upstream: third_party/blink/renderer/platform/fonts/segmented_font_data.cc

#include "mitto/fonts/segmented_font_data.h"

#include <algorithm>
#include <utility>

#include "base/check.h"

namespace mitto::fonts {

SegmentedFontData::SegmentedFontData() = default;

SegmentedFontData::~SegmentedFontData() = default;

void SegmentedFontData::AppendFace(
    scoped_refptr<const SimpleFontData> font_data,
    scoped_refptr<const UnicodeRangeSet> range_set) {
  CHECK(font_data);
  faces_.push_back(
      {.font_data = std::move(font_data), .range_set = std::move(range_set)});
}

bool SegmentedFontData::ContainsCharacter(uint32_t character) const {
  return std::ranges::any_of(faces_, [character](const auto& face) {
    return face.Contains(character);
  });
}

const SimpleFontData& SegmentedFontData::FontDataForCharacter(
    uint32_t character) const {
  CHECK(!faces_.empty());
  const auto found = std::ranges::find_if(
      faces_,
      [character](const auto& face) { return face.Contains(character); });
  return *(found != faces_.end() ? *found : faces_.front()).font_data;
}

bool SegmentedFontData::IsCustomFont() const {
  // All segmented fonts are custom fonts.
  return true;
}

bool SegmentedFontData::IsLoading() const {
  return std::ranges::any_of(
      faces_, [](const auto& face) { return face.font_data->IsLoading(); });
}

// Returns true if any of the sub fonts are loadingFallback.
bool SegmentedFontData::IsLoadingFallback() const {
  return std::ranges::any_of(faces_, [](const auto& face) {
    return face.font_data->IsLoadingFallback();
  });
}

bool SegmentedFontData::ShouldSkipDrawing() const {
  return std::ranges::any_of(faces_, [](const auto& face) {
    return face.font_data->ShouldSkipDrawing();
  });
}

uint32_t SegmentedFontData::FrameWithoutWait(uint32_t frame) const {
  for (const auto& face : faces_) {
    frame = face.font_data->FrameWithoutWait(frame);
  }
  return frame;
}

const SegmentedFontData* SegmentedFontData::AsSegmented() const {
  return this;
}

}  // namespace mitto::fonts
