// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/local_font_face_source.cc

#include "mitto/dom/local_font_face_source.h"

#include <utility>

namespace mitto {

LocalFontFaceSource::LocalFontFaceSource(
    scoped_refptr<const fonts::FontCustomPlatformData> font)
    : font_(std::move(font)) {}

LocalFontFaceSource::~LocalFontFaceSource() = default;

bool LocalFontFaceSource::IsLocalNonBlocking() const {
  return true;
}

bool LocalFontFaceSource::IsValid() const {
  return !!font_;
}

scoped_refptr<const fonts::SimpleFontData> LocalFontFaceSource::CreateFontData(
    const fonts::FontDescription& description,
    const fonts::FontSelectionCapabilities& capabilities) {
  return font_->GetFontData(description, capabilities);
}

}  // namespace mitto
