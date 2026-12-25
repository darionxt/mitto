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
// Upstream: third_party/blink/renderer/core/css/font_face_cache.cc

#include "mitto/dom/font_face_cache.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_segmented_font_face.h"
#include "mitto/dom/font_face.h"
#include "mitto/fonts/font_selection_algorithm.h"
#include "mitto/fonts/machine_fonts.h"

namespace mitto {

FontFaceCache::FontFaceCache() = default;

FontFaceCache::~FontFaceCache() = default;

void FontFaceCache::Trace(cppgc::Visitor* visitor) const {
  for (const auto& [name, family] : families_) {
    for (const cppgc::Member<CssSegmentedFontFace>& group : family) {
      visitor->Trace(group);
    }
  }
  for (const auto& [name, results] : query_results_) {
    for (const auto& [request, group] : results) {
      visitor->Trace(group);
    }
  }
  for (const auto& [rule, font_face] : faces_of_rules_) {
    visitor->Trace(font_face);
  }
  css_connected_font_faces_.Trace(visitor);
}

FontFace* FontFaceCache::FaceOf(const StyleRuleFontFace& rule) const {
  const auto found = faces_of_rules_.find(&rule);
  return found == faces_of_rules_.end() ? nullptr : found->second.Get();
}

void FontFaceCache::Add(const StyleRuleFontFace& rule, FontFace& font_face) {
  if (faces_of_rules_.try_emplace(&rule, &font_face).second) {
    AddFontFace(font_face, /*css_connected=*/true);
  }
}

bool FontFaceCache::ClearCssConnected() {
  if (faces_of_rules_.empty()) {
    return false;
  }
  for (const auto& [rule, font_face] : faces_of_rules_) {
    RemoveFontFace(*font_face, /*css_connected=*/true);
  }
  faces_of_rules_.clear();
  return true;
}

void FontFaceCache::AddFontFace(FontFace& font_face, bool css_connected) {
  const fonts::FontSelectionCapabilities capabilities =
      font_face.GetFontSelectionCapabilities();
  DCHECK(capabilities.IsValid());

  const std::string name = fonts::FoldName(font_face.FamilyNameUnquoted());
  CapabilitiesSet& family = families_[name];
  auto group = std::ranges::find_if(
      family, [&capabilities](const CssSegmentedFontFace* other) {
        return other->GetFontSelectionCapabilities() == capabilities;
      });
  if (group == family.end()) {
    family.emplace_back(
        bindings::MakeGarbageCollected<CssSegmentedFontFace>(capabilities));
    group = std::prev(family.end());
  }
  (*group)->AddFontFace(font_face, css_connected);
  if (css_connected) {
    css_connected_font_faces_.push_back(&font_face);
  }
  query_results_.erase(name);
}

bool FontFaceCache::RemoveFontFace(FontFace& font_face, bool css_connected) {
  const std::string name = fonts::FoldName(font_face.FamilyNameUnquoted());
  auto family = families_.find(name);
  if (family != families_.end()) {
    if (!RemoveFromFamily(family, font_face)) {
      return false;
    }
  } else {
    // The face's family is another than when it was added.
    for (family = families_.begin(); family != families_.end(); ++family) {
      if (RemoveFromFamily(family, font_face)) {
        break;
      }
    }
    if (family == families_.end()) {
      return false;
    }
  }
  if (family->second.empty()) {
    families_.erase(family);
  }
  query_results_.erase(name);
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
  const std::string name = fonts::FoldName(family);
  const auto found = families_.find(name);
  if (found == families_.end()) {
    return nullptr;
  }
  const auto [result, is_new] = query_results_[name].try_emplace(request);
  if (!is_new) {
    return result->second.Get();
  }

  fonts::FontSelectionCapabilities bounds;
  for (const cppgc::Member<CssSegmentedFontFace>& group : found->second) {
    bounds.Expand(group->GetFontSelectionCapabilities());
  }
  const fonts::FontSelectionAlgorithm algorithm(request, bounds);
  CssSegmentedFontFace* best = nullptr;
  for (const cppgc::Member<CssSegmentedFontFace>& group : found->second) {
    if (!best || algorithm.IsBetterMatchForRequest(
                     group->GetFontSelectionCapabilities(),
                     best->GetFontSelectionCapabilities())) {
      best = group.Get();
    }
  }
  result->second = best;
  return best;
}

bool FontFaceCache::RemoveFromFamily(
    std::map<std::string, CapabilitiesSet>::iterator family,
    FontFace& font_face) {
  // The face's capabilities may be others than when it was added.
  CapabilitiesSet& groups = family->second;
  const auto group =
      std::ranges::find_if(groups, [&font_face](CssSegmentedFontFace* group) {
        return group->RemoveFontFace(font_face);
      });
  if (group == groups.end()) {
    return false;
  }
  if ((*group)->IsEmpty()) {
    groups.erase(group);
  }
  return true;
}

}  // namespace mitto
