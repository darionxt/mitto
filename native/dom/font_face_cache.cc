// Copyright (C) 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright (C) 2017 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/font_face_cache.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_types.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_types.h

#include "mitto/dom/font_face_cache.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_segmented_font_face.h"
#include "mitto/dom/font_face.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selection_algorithm.h"
#include "mitto/fonts/machine_fonts.h"
#include "mitto/string_hasher.h"

namespace mitto {

namespace {

// FontSelectionRange::UniqueValue(). A slope below 0 has its sign in all of the
// upper half.
uint32_t UniqueValue(const fonts::FontSelectionRange& range) {
  return static_cast<uint32_t>(range.minimum.quarters()) << 16 |
         static_cast<uint32_t>(range.maximum.quarters());
}

}  // namespace

FontFaceCache::FontFaceCache() = default;

FontFaceCache::~FontFaceCache() = default;

void FontFaceCache::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(families_);
  visitor->Trace(faces_of_rules_);
  visitor->Trace(css_connected_font_faces_);
}

FontFace* FontFaceCache::FaceOf(const StyleRuleFontFace& rule) const {
  const auto found = rule_index_.find(&rule);
  return found == rule_index_.end() ? nullptr : faces_of_rules_[found->second];
}

void FontFaceCache::Add(const StyleRuleFontFace& rule, FontFace& font_face) {
  if (rule_index_.try_emplace(&rule, faces_of_rules_.size()).second) {
    faces_of_rules_.push_back(&font_face);
    AddFontFace(font_face, /*css_connected=*/true);
  }
}

bool FontFaceCache::ClearCssConnected() {
  if (faces_of_rules_.empty()) {
    return false;
  }
  for (size_t i = 0; i < faces_of_rules_.size(); ++i) {
    RemoveFontFace(*faces_of_rules_[i], /*css_connected=*/true);
  }
  faces_of_rules_.clear();
  rule_index_.clear();
  return true;
}

void FontFaceCache::AddFontFace(FontFace& font_face, bool css_connected) {
  DCHECK(font_face.GetFontSelectionCapabilities().IsValid());

  std::string name = fonts::FoldName(font_face.FamilyNameUnquoted());
  Family* family = Find(name);
  if (!family) {
    family_index_.emplace(name, families_.size());
    family = bindings::MakeGarbageCollected<Family>(std::move(name));
    families_.push_back(family);
  }
  family->AddFontFace(font_face, css_connected);
  if (css_connected) {
    css_connected_font_faces_.push_back(&font_face);
  }
  family->ClearResults();
}

bool FontFaceCache::RemoveFontFace(FontFace& font_face, bool css_connected) {
  Family* const named = Find(fonts::FoldName(font_face.FamilyNameUnquoted()));
  Family* family = named;
  if (family) {
    if (!family->RemoveFontFace(font_face)) {
      return false;
    }
  } else {
    // The face's family is another than when it was added.
    for (size_t i = 0; i < families_.size() && !family; ++i) {
      if (families_[i]->RemoveFontFace(font_face)) {
        family = families_[i];
      }
    }
    if (!family) {
      return false;
    }
  }
  if (family->IsEmpty()) {
    Remove(*family);
  }
  // FontSelectionQueryCache::Remove() of the name that the face has now: the
  // family that it was in keeps what styles have asked for.
  if (named) {
    named->ClearResults();
  }
  if (css_connected) {
    css_connected_font_faces_.EraseIf(
        [&font_face](const FontFace* other) { return other == &font_face; });
  }
  return true;
}

CssSegmentedFontFace* FontFaceCache::Get(
    const fonts::FontSelectionRequest& request,
    std::u16string_view family) {
  if (families_.empty()) {
    return nullptr;
  }
  Family* const found = Find(fonts::FoldName(family));
  return found ? found->Get(request) : nullptr;
}

bool FontFaceCache::MayLoadFonts() const {
  for (size_t i = 0; i < families_.size(); ++i) {
    if (families_[i]->MayLoadFonts()) {
      return true;
    }
  }
  return false;
}

bool FontFaceCache::MayLoadFontsOf(const fonts::FontDescription& description) {
  const fonts::FontSelectionRequest request =
      description.GetFontSelectionRequest();
  return std::ranges::any_of(
      description.families, [this, &request](const fonts::FontFamily& family) {
        const CssSegmentedFontFace* const faces =
            family.is_generic ? nullptr : Get(request, family.name);
        return faces && faces->MayLoadFonts();
      });
}

void FontFaceCache::DidPaint() {
  for (size_t i = 0; i < families_.size(); ++i) {
    families_[i]->DidPaint();
  }
}

FontFaceCache::Family* FontFaceCache::Find(const std::string& name) const {
  const auto found = family_index_.find(name);
  return found == family_index_.end() ? nullptr : families_[found->second];
}

void FontFaceCache::Remove(const Family& family) {
  // The last one takes its place.
  const auto found = family_index_.find(family.name());
  Family* const last = families_.back();
  families_.set(found->second, last);
  family_index_[last->name()] = found->second;
  families_.pop_back();
  family_index_.erase(found);
}

FontFaceCache::Family::Family(std::string name) : name_(std::move(name)) {}

FontFaceCache::Family::~Family() = default;

void FontFaceCache::Family::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(groups_);
  visitor->Trace(results_);
}

void FontFaceCache::Family::AddFontFace(FontFace& font_face,
                                        bool css_connected) {
  const fonts::FontSelectionCapabilities capabilities =
      font_face.GetFontSelectionCapabilities();
  const size_t* index = index_.Find(capabilities);
  if (!index) {
    index_.Insert(capabilities, groups_.size());
    groups_.push_back(
        bindings::MakeGarbageCollected<CssSegmentedFontFace>(capabilities));
    index = index_.Find(capabilities);
  }
  groups_[*index]->AddFontFace(font_face, css_connected);
}

bool FontFaceCache::Family::RemoveFontFace(FontFace& font_face) {
  // The face's capabilities may be others than when it was added.
  size_t index = 0;
  while (index < groups_.size() && !groups_[index]->RemoveFontFace(font_face)) {
    ++index;
  }
  if (index == groups_.size()) {
    return false;
  }
  CssSegmentedFontFace& group = *groups_[index];
  if (group.IsEmpty()) {
    // The last one takes its place.
    CssSegmentedFontFace* const last = groups_.back();
    *index_.Find(last->GetFontSelectionCapabilities()) = index;
    groups_.set(index, last);
    groups_.pop_back();
    index_.Erase(group.GetFontSelectionCapabilities());
  }
  return true;
}

CssSegmentedFontFace* FontFaceCache::Family::Get(
    const fonts::FontSelectionRequest& request) {
  const auto [result, is_new] =
      result_index_.try_emplace(request, results_.size());
  if (!is_new) {
    return results_[result->second];
  }

  fonts::FontSelectionCapabilities bounds;
  for (const auto& [capabilities, index] : index_) {
    bounds.Expand(capabilities);
  }
  const fonts::FontSelectionAlgorithm algorithm(request, bounds);
  const auto* best = &*index_.begin();
  for (const auto& entry : index_) {
    if (algorithm.IsBetterMatchForRequest(entry.key, best->key)) {
      best = &entry;
    }
  }
  results_.push_back(groups_[best->value]);
  return results_.back();
}

bool FontFaceCache::Family::MayLoadFonts() const {
  for (size_t i = 0; i < groups_.size(); ++i) {
    if (groups_[i]->MayLoadFonts()) {
      return true;
    }
  }
  return false;
}

void FontFaceCache::Family::DidPaint() {
  for (size_t i = 0; i < groups_.size(); ++i) {
    groups_[i]->DidPaint();
  }
}

void FontFaceCache::Family::ClearResults() {
  results_.clear();
  result_index_.clear();
}

uint32_t FontFaceCache::Family::CapabilitiesHashTraits::Hash(
    KeyView capabilities) {
  // FontSelectionCapabilitiesHashTraits::GetHash(), whose last number says that
  // the key is not a deleted one.
  const uint32_t numbers[] = {UniqueValue(capabilities.width),
                              UniqueValue(capabilities.slope),
                              UniqueValue(capabilities.weight), 0};
  return static_cast<uint32_t>(RapidHash(base::as_byte_span(numbers)));
}

}  // namespace mitto
