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
// Upstream: third_party/blink/renderer/core/css/css_font_face.cc

#include "mitto/dom/css_font_face.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/css_font_face_source.h"
#include "mitto/dom/css_segmented_font_face.h"
#include "mitto/dom/document.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/font_face_set.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_metrics_override.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/font_size_adjust.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

using LoadStatus = FontFace::LoadStatus;

// String::CodePointAtOrZero(0).
uint32_t FirstCharacter(std::u16string_view text) {
  if (text.empty()) {
    return 0;
  }
  return text.size() > 1 && U16_IS_LEAD(text[0]) && U16_IS_TRAIL(text[1])
             ? U16_GET_SUPPLEMENTARY(text[0], text[1])
             : text[0];
}

}  // namespace

CssFontFace::CssFontFace(FontFace& font_face,
                         std::vector<fonts::UnicodeRange> ranges)
    : font_face_(&font_face) {
  UpdateRanges(std::move(ranges));
}

CssFontFace::~CssFontFace() = default;

void CssFontFace::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(font_face_);
  visitor->Trace(segmented_font_faces_);
  visitor->Trace(sources_);
}

void CssFontFace::UpdateRanges(std::vector<fonts::UnicodeRange> ranges) {
  ranges_ = base::MakeRefCounted<fonts::UnicodeRangeSet>(std::move(ranges));
}

void CssFontFace::AddSegmentedFontFace(
    CssSegmentedFontFace& segmented_font_face) {
  DCHECK(!std::ranges::contains(segmented_font_faces_.ToStdVector(),
                                &segmented_font_face));
  segmented_font_faces_.push_back(&segmented_font_face);
}

void CssFontFace::RemoveSegmentedFontFace(
    CssSegmentedFontFace& segmented_font_face) {
  segmented_font_faces_.EraseIf(
      [&segmented_font_face](const CssSegmentedFontFace* other) {
        return other == &segmented_font_face;
      });
}

void CssFontFace::AddSource(CssFontFaceSource& source) {
  sources_.push_back(&source);
}

void CssFontFace::SetLoadStatus(LoadStatus status) {
  if (font_face_->GetLoadStatus() == status) {
    return;
  }
  if (status == LoadStatus::kError) {
    font_face_->SetError();
  } else {
    font_face_->SetLoadStatus(status);
  }
  if (status == LoadStatus::kLoading && !segmented_font_faces_.empty()) {
    if (Document* const document = font_face_->GetDocument()) {
      document->Fonts()->BeginFontLoading(*font_face_);
    }
  }
}

void CssFontFace::SetDisplay(FontDisplay display) {
  for (CssFontFaceSource* const source : sources_.ToVector()) {
    source->SetDisplay(display);
  }
}

void CssFontFace::DidBeginLoad() {
  if (font_face_->GetLoadStatus() == LoadStatus::kUnloaded) {
    SetLoadStatus(LoadStatus::kLoading);
  }
}

bool CssFontFace::FontLoaded(CssFontFaceSource& source) {
  if (!IsValid() || &source != sources_[0]) {
    return false;
  }
  if (font_face_->GetLoadStatus() == LoadStatus::kLoading) {
    if (source.IsValid()) {
      SetLoadStatus(LoadStatus::kLoaded);
    } else if (source.IsInFailurePeriod()) {
      sources_.clear();
      SetLoadStatus(LoadStatus::kError);
    } else {
      sources_.erase(0);
      Load();
    }
  }
  for (CssSegmentedFontFace* const group : segmented_font_faces_.ToVector()) {
    group->FontFaceInvalidated();
  }
  return true;
}

scoped_refptr<const fonts::SimpleFontData> CssFontFace::GetFontData(
    const fonts::FontDescription& description) {
  if (!IsValid()) {
    return nullptr;
  }
  // https://drafts.csswg.org/css-fonts-5/#descdef-font-face-size-adjust
  fonts::FontDescription adjusted_description =
      font_face_->HasSizeAdjust()
          ? description.SizeAdjustedFontDescription(font_face_->GetSizeAdjust())
          : description;
  adjusted_description.MergeFontFeatureSettingsWithDescriptor(
      font_face_->GetFontFeatureSettings());
  adjusted_description.MergeFontVariationSettingsWithDescriptor(
      font_face_->GetFontVariationSettings());

  // https://drafts.csswg.org/css-fonts-4/#src-desc
  while (!sources_.empty()) {
    CssFontFaceSource& source = *sources_[0];
    // The next family of the style is to be tried.
    if (source.IsInFailurePeriod()) {
      return nullptr;
    }
    const fonts::FontSelectionCapabilities capabilities =
        font_face_->GetFontSelectionCapabilities();
    scoped_refptr<const fonts::SimpleFontData> font_data =
        source.GetFontData(adjusted_description, capabilities);
    if (font_data) {
      // `font-size-adjust` goes by the metrics of the font itself.
      if (adjusted_description.size_adjust) {
        if (const std::optional<float> size =
                fonts::MetricsMultiplierAdjustedFontSize(
                    *font_data, adjusted_description)) {
          adjusted_description.adjusted_size = *size;
          font_data = source.GetFontData(adjusted_description, capabilities);
        }
      }
      if (font_face_->HasFontMetricsOverride()) {
        font_data = font_data->MetricsOverriddenFontData(
            font_face_->GetFontMetricsOverride());
      }
      // The source may have begun its load for another face, or need none.
      if (font_face_->GetLoadStatus() == LoadStatus::kUnloaded &&
          (source.IsLoading() || source.IsLoaded())) {
        SetLoadStatus(LoadStatus::kLoading);
      }
      if (font_face_->GetLoadStatus() == LoadStatus::kLoading &&
          source.IsLoaded()) {
        SetLoadStatus(LoadStatus::kLoaded);
      }
      return font_data;
    }
    sources_.erase(0);
  }

  if (font_face_->GetLoadStatus() == LoadStatus::kUnloaded) {
    SetLoadStatus(LoadStatus::kLoading);
  }
  if (font_face_->GetLoadStatus() == LoadStatus::kLoading) {
    SetLoadStatus(LoadStatus::kError);
  }
  return nullptr;
}

bool CssFontFace::MaybeLoadFont(std::u16string_view text) {
  if (!ranges_->Contains(FirstCharacter(text))) {
    return false;
  }
  if (font_face_->GetLoadStatus() == LoadStatus::kUnloaded) {
    Load();
  }
  return true;
}

bool CssFontFace::FallbackVisibilityChanged(CssFontFaceSource& source) {
  if (!IsValid() || &source != sources_[0]) {
    return false;
  }
  for (CssSegmentedFontFace* const group : segmented_font_faces_.ToVector()) {
    group->FontFaceInvalidated();
  }
  return true;
}

bool CssFontFace::MayLoad() const {
  return font_face_->GetLoadStatus() == LoadStatus::kUnloaded ||
         (!sources_.empty() && sources_[0]->AwaitsFallback());
}

void CssFontFace::DidPaint() {
  for (CssFontFaceSource* const source : sources_.ToVector()) {
    source->DidPaint();
  }
}

void CssFontFace::Load() {
  if (font_face_->GetLoadStatus() == LoadStatus::kUnloaded) {
    SetLoadStatus(LoadStatus::kLoading);
  }
  DCHECK(font_face_->GetLoadStatus() == LoadStatus::kLoading);

  while (!sources_.empty()) {
    CssFontFaceSource& source = *sources_[0];
    if (source.IsValid()) {
      if (source.IsLoaded()) {
        SetLoadStatus(LoadStatus::kLoaded);
      } else {
        source.BeginLoadIfNeeded();
      }
      return;
    }
    sources_.erase(0);
  }
  SetLoadStatus(LoadStatus::kError);
}

}  // namespace mitto
