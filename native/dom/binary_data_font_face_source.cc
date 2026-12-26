// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/binary_data_font_face_source.cc

#include "mitto/dom/binary_data_font_face_source.h"

#include <utility>

#include "mitto/fonts/custom_font_data.h"

namespace mitto {

BinaryDataFontFaceSource::BinaryDataFontFaceSource(
    scoped_refptr<const fonts::FontCustomPlatformData> font)
    : font_(std::move(font)) {}

BinaryDataFontFaceSource::~BinaryDataFontFaceSource() = default;

bool BinaryDataFontFaceSource::IsValid() const {
  return !!font_;
}

scoped_refptr<const fonts::SimpleFontData>
BinaryDataFontFaceSource::CreateFontData(
    const fonts::FontDescription& description,
    const fonts::FontSelectionCapabilities& capabilities) {
  return font_->GetFontData(description, capabilities,
                            base::MakeRefCounted<fonts::CustomFontData>());
}

}  // namespace mitto
