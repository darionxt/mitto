// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google, Inc.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/css/remote_font_face_source.cc
// Upstream: third_party/blink/renderer/core/css/css_custom_font_data.h

#include "mitto/dom/remote_font_face_source.h"

#include <string>
#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/css_font_face.h"
#include "mitto/dom/document.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/page_messages.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// CSSCustomFontData. A font lives longer than the face it stands in for, whose
// source has it in a table.
class RemoteFontFaceSource::LoadingFontData final
    : public fonts::CustomFontData {
 public:
  explicit LoadingFontData(RemoteFontFaceSource& source)
      : source_(&source),
        is_visible_(source.period_ != DisplayPeriod::kBlock),
        frames_of_wait_(source.frames_of_wait_),
        is_loading_(source.IsLoading()) {}

  // fonts::CustomFontData:
  void BeginLoadIfNeeded() const override {
    if (!is_loading_ && source_) {
      is_loading_ = true;
      source_->BeginLoadIfNeeded();
    }
  }
  bool IsLoading() const override { return is_loading_; }
  bool IsLoadingFallback() const override { return true; }
  bool ShouldSkipDrawing() const override {
    return !is_visible_ && is_loading_;
  }
  bool IsPendingDataUrl() const override {
    return source_ && source_->IsPendingDataUrl();
  }
  fonts::FramesOfWait GetFramesOfWait() const override {
    return frames_of_wait_;
  }

 private:
  ~LoadingFontData() override = default;

  const cppgc::WeakPersistent<RemoteFontFaceSource> source_;
  const bool is_visible_;
  const fonts::FramesOfWait frames_of_wait_;
  mutable bool is_loading_;
};

// Of a font that has come.
class RemoteFontFaceSource::LoadedFontData final
    : public fonts::CustomFontData {
 public:
  explicit LoadedFontData(const fonts::FramesOfWait& frames_of_wait)
      : frames_of_wait_(frames_of_wait) {}

  // fonts::CustomFontData:
  fonts::FramesOfWait GetFramesOfWait() const override {
    return frames_of_wait_;
  }

 private:
  ~LoadedFontData() override = default;

  const fonts::FramesOfWait frames_of_wait_;
};

RemoteFontFaceSource::RemoteFontFaceSource(Document& document,
                                           CssFontFace& font_face,
                                           FontDisplay display)
    : document_(&document),
      font_face_(&font_face),
      display_(display),
      period_(ComputePeriod()) {}

RemoteFontFaceSource::~RemoteFontFaceSource() = default;

void RemoteFontFaceSource::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(font_face_);
  visitor->Trace(resource_);
  CssFontFaceSource::Trace(visitor);
}

void RemoteFontFaceSource::SetResource(Resource& resource) {
  DCHECK(!resource_ && !font_);
  resource_ = &resource;
  // Resource::DidAddClient(). A load that still runs is not of the memory
  // cache, whoever began it.
  has_finished_from_memory_cache_ = resource.IsLoaded();
  resource.AddClient(this);
}

bool RemoteFontFaceSource::IsLoaded() const {
  return !resource_;
}

bool RemoteFontFaceSource::IsValid() const {
  return resource_ || font_;
}

bool RemoteFontFaceSource::IsInFailurePeriod() const {
  return period_ == DisplayPeriod::kFailure;
}

bool RemoteFontFaceSource::IsLoading() const {
  return resource_ && resource_->IsLoading();
}

bool RemoteFontFaceSource::IsPendingDataUrl() const {
  return resource_ && resource_->Url().SchemeIs(url::kDataScheme);
}

void RemoteFontFaceSource::BeginLoadIfNeeded() {
  Window* const window = document_->DefaultView();
  if (IsLoaded() || !window) {
    return;
  }
  resource_->StartLoadIfNeeded(/*load_blocking=*/true);
  // A link preload may have begun the load without them.
  resource_->StartLoadLimitTimersIfNecessary(*window);
  NoteBeginOfWait();
  font_face_->DidBeginLoad();
}

void RemoteFontFaceSource::SetDisplay(FontDisplay display) {
  if (IsLoaded()) {
    return;
  }
  display_ = display;
  UpdatePeriod();
}

bool RemoteFontFaceSource::AwaitsFallback() const {
  return display_ == FontDisplay::kOptional && !IsLoaded() && !has_fallback_;
}

void RemoteFontFaceSource::DidPaint() {
  if (!IsLoaded() && has_fallback_) {
    was_painted_while_pending_ = true;
  }
}

void RemoteFontFaceSource::NotifyFinished(Resource& resource) {
  DCHECK(resource_ == &resource);
  // No promise is rejected as the document goes: https://crbug.com/960290
  Window* const window = document_->DefaultView();
  if (!window) {
    return;
  }

  const bool check_integrity =
      resource.ForceIntegrityChecks() ||
      (bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
           ->features()
           .IsEnabled(
               bindings::RuntimeFeature::kCSSResourceIntegrityEnforcement) &&
       !resource.Integrity().empty());
  if (check_integrity) {
    for (const std::string& message : resource.IntegrityReport()) {
      window->AddConsoleMessage(ConsoleLevel::kError, message);
    }
  }
  // One whose check fails is like one that did not come.
  if (!check_integrity || resource.PassedIntegrityChecks()) {
    font_ = resource.GetCustomFontData();
  }
  if (resource.GetStatus() == ResourceStatus::kDecodeError) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        base::StrCat(
            {"Failed to decode downloaded font: ", ElidedUrl(resource.Url())}));
    if (!resource.OtsParsingMessage().empty()) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          base::StrCat({"OTS parsing error: ", resource.OtsParsingMessage()}));
    }
  }

  if (font_ && period_ == DisplayPeriod::kBlock) {
    NoteEndOfWait();
  }

  resource_ = nullptr;
  resource.RemoveClient(this);
  ClearTable();

  has_finished_before_rendering_began_ = !document_->RenderingHasBegun();
  if (has_finished_from_memory_cache_) {
    period_ = DisplayPeriod::kNotApplicable;
  } else {
    UpdatePeriod();
  }

  if (font_face_->FontLoaded(*this)) {
    if (StyleEngine* const engine = document_->GetStyleEngine()) {
      engine->FontsNeedUpdate(fonts::FontInvalidationReason::kFontFaceLoaded);
    }
  }
}

void RemoteFontFaceSource::FontLoadShortLimitExceeded(Resource& resource) {
  if (IsLoaded()) {
    return;
  }
  phase_ = Phase::kShortLimitExceeded;
  UpdatePeriod();
}

void RemoteFontFaceSource::FontLoadLongLimitExceeded(Resource& resource) {
  if (IsLoaded()) {
    return;
  }
  phase_ = Phase::kLongLimitExceeded;
  UpdatePeriod();
}

void RemoteFontFaceSource::UpdatePeriod() {
  const DisplayPeriod last_period = std::exchange(period_, ComputePeriod());
  // The font that stands in is not to be seen while this one loads in its block
  // period.
  if (!IsLoading() || last_period == period_ ||
      (last_period != DisplayPeriod::kBlock &&
       period_ != DisplayPeriod::kBlock)) {
    return;
  }
  if (period_ == DisplayPeriod::kBlock) {
    NoteBeginOfWait();
  } else {
    NoteEndOfWait();
  }
  ClearTable();
  if (font_face_->FallbackVisibilityChanged(*this)) {
    if (StyleEngine* const engine = document_->GetStyleEngine()) {
      engine->FontsNeedUpdate(
          fonts::FontInvalidationReason::kGeneralInvalidation);
    }
  }
}

void RemoteFontFaceSource::NoteBeginOfWait() {
  if (!frames_of_wait_.begin && IsLoading() &&
      period_ == DisplayPeriod::kBlock) {
    const PaintTiming* const timing = document_->GetPaintTiming();
    frames_of_wait_.begin =
        timing ? timing->NextFrame() : PaintTiming::kFirstFrame;
  }
}

void RemoteFontFaceSource::NoteEndOfWait() {
  if (PaintTiming* const timing = document_->GetPaintTiming()) {
    frames_of_wait_.end = timing->DidEndWaitForFont();
  }
}

RemoteFontFaceSource::DisplayPeriod RemoteFontFaceSource::ComputePeriod()
    const {
  switch (display_) {
    // Chrome also ends the block period of `auto` as soon as the page's largest
    // paint would wait for it, and on a slow network.
    case FontDisplay::kAuto:
    case FontDisplay::kBlock:
      return phase_ == Phase::kLongLimitExceeded ? DisplayPeriod::kSwap
                                                 : DisplayPeriod::kBlock;
    case FontDisplay::kSwap:
      return DisplayPeriod::kSwap;
    case FontDisplay::kFallback:
      if (phase_ == Phase::kNoLimitExceeded) {
        return DisplayPeriod::kBlock;
      }
      return phase_ == Phase::kShortLimitExceeded ? DisplayPeriod::kSwap
                                                  : DisplayPeriod::kFailure;
    case FontDisplay::kOptional:
      return document_->RenderingHasBegun() &&
                     !has_finished_from_memory_cache_ &&
                     !has_finished_before_rendering_began_ &&
                     was_painted_while_pending_
                 ? DisplayPeriod::kFailure
                 : DisplayPeriod::kSwap;
  }
  NOTREACHED();
}

scoped_refptr<const fonts::SimpleFontData> RemoteFontFaceSource::CreateFontData(
    const fonts::FontDescription& description,
    const fonts::FontSelectionCapabilities& capabilities) {
  if (IsInFailurePeriod()) {
    return nullptr;
  }
  if (!IsLoaded()) {
    StyleEngine* const engine = document_->GetStyleEngine();
    if (!engine) {
      return nullptr;
    }
    has_fallback_ = true;
    NoteBeginOfWait();
    return engine->GetFontCache().GetLoadingFallbackFontData(
        description, base::MakeRefCounted<LoadingFontData>(*this));
  }
  return font_->GetFontData(
      description, capabilities,
      base::MakeRefCounted<LoadedFontData>(frames_of_wait_));
}

}  // namespace mitto
