// Copyright (C) 2007, 2008, 2010, 2011 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_font_face_source.cc

#include "mitto/dom/css_font_face_source.h"

#include <stddef.h>

#include <utility>

namespace mitto {

namespace {

// Blink keeps each font as long as something uses it.
constexpr size_t kMaxFonts = 64;

}  // namespace

CssFontFaceSource::CssFontFaceSource() : font_data_table_(kMaxFonts) {}

CssFontFaceSource::~CssFontFaceSource() = default;

bool CssFontFaceSource::IsLocalNonBlocking() const {
  return false;
}

bool CssFontFaceSource::IsLoading() const {
  return false;
}

bool CssFontFaceSource::IsLoaded() const {
  return true;
}

bool CssFontFaceSource::IsInFailurePeriod() const {
  return false;
}

bool CssFontFaceSource::AwaitsFallback() const {
  return false;
}

scoped_refptr<const fonts::SimpleFontData> CssFontFaceSource::GetFontData(
    const fonts::FontDescription& description,
    const fonts::FontSelectionCapabilities& capabilities) {
  if (!IsValid()) {
    return nullptr;
  }
  if (IsLocalNonBlocking()) {
    return CreateFontData(description, capabilities);
  }
  fonts::FontCacheKey key = description.CacheKey();
  if (const auto found = font_data_table_.Get(key);
      found != font_data_table_.end()) {
    return found->second;
  }
  scoped_refptr<const fonts::SimpleFontData> font_data =
      CreateFontData(description, capabilities);
  font_data_table_.Put(std::move(key), font_data);
  return font_data;
}

}  // namespace mitto
