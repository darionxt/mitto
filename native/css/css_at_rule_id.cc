// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_at_rule_id.h"

#include <algorithm>

#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_name_lookup.h"

namespace mitto {

using bindings::RuntimeFeature;

namespace {

struct AtRuleEntry {
  std::string_view name;
  CssAtRuleId id;
};

// Sorted by name for FindCssName().
constexpr AtRuleEntry kAtRuleEntries[] = {
    {"-webkit-keyframes", CssAtRuleId::kWebkitKeyframes},
    {"annotation", CssAtRuleId::kAnnotation},
    {"bottom-center", CssAtRuleId::kBottomCenter},
    {"bottom-left", CssAtRuleId::kBottomLeft},
    {"bottom-left-corner", CssAtRuleId::kBottomLeftCorner},
    {"bottom-right", CssAtRuleId::kBottomRight},
    {"bottom-right-corner", CssAtRuleId::kBottomRightCorner},
    {"character-variant", CssAtRuleId::kCharacterVariant},
    {"charset", CssAtRuleId::kCharset},
    {"container", CssAtRuleId::kContainer},
    {"counter-style", CssAtRuleId::kCounterStyle},
    {"font-face", CssAtRuleId::kFontFace},
    {"font-feature-values", CssAtRuleId::kFontFeatureValues},
    {"font-palette-values", CssAtRuleId::kFontPaletteValues},
    {"import", CssAtRuleId::kImport},
    {"keyframes", CssAtRuleId::kKeyframes},
    {"layer", CssAtRuleId::kLayer},
    {"left-bottom", CssAtRuleId::kLeftBottom},
    {"left-middle", CssAtRuleId::kLeftMiddle},
    {"left-top", CssAtRuleId::kLeftTop},
    {"media", CssAtRuleId::kMedia},
    {"namespace", CssAtRuleId::kNamespace},
    {"ornaments", CssAtRuleId::kOrnaments},
    {"page", CssAtRuleId::kPage},
    {"position-try", CssAtRuleId::kPositionTry},
    {"property", CssAtRuleId::kProperty},
    {"right-bottom", CssAtRuleId::kRightBottom},
    {"right-middle", CssAtRuleId::kRightMiddle},
    {"right-top", CssAtRuleId::kRightTop},
    {"scope", CssAtRuleId::kScope},
    {"starting-style", CssAtRuleId::kStartingStyle},
    {"styleset", CssAtRuleId::kStyleset},
    {"stylistic", CssAtRuleId::kStylistic},
    {"supports", CssAtRuleId::kSupports},
    {"swash", CssAtRuleId::kSwash},
    {"top-center", CssAtRuleId::kTopCenter},
    {"top-left", CssAtRuleId::kTopLeft},
    {"top-left-corner", CssAtRuleId::kTopLeftCorner},
    {"top-right", CssAtRuleId::kTopRight},
    {"top-right-corner", CssAtRuleId::kTopRightCorner},
    {"view-transition", CssAtRuleId::kViewTransition},
};

constexpr size_t kLongestAtRuleName = 19;

static_assert(std::ranges::is_sorted(kAtRuleEntries, {}, &AtRuleEntry::name));

// The at-rules that are there only with a feature.
struct FlaggedAtRuleEntry {
  std::string_view name;
  CssAtRuleId id;
  RuntimeFeature feature;
};

constexpr FlaggedAtRuleEntry kFlaggedAtRuleEntries[] = {
    {"apply", CssAtRuleId::kApplyMixin, RuntimeFeature::kCSSMixins},
    {"contents", CssAtRuleId::kContents, RuntimeFeature::kCSSMixins},
    {"custom-media", CssAtRuleId::kCustomMedia,
     RuntimeFeature::kCSSCustomMedia},
    {"function", CssAtRuleId::kFunction, RuntimeFeature::kCSSFunctions},
    {"location", CssAtRuleId::kLocation, RuntimeFeature::kRouteMatching},
    {"mixin", CssAtRuleId::kMixin, RuntimeFeature::kCSSMixins},
    {"navigation", CssAtRuleId::kNavigation, RuntimeFeature::kRouteMatching},
    {"private", CssAtRuleId::kPrivate, RuntimeFeature::kCSSPrivate},
    {"result", CssAtRuleId::kResult, RuntimeFeature::kCSSMixins},
};

}  // namespace

CssAtRuleId CssAtRuleIdFromName(std::u16string_view name,
                                const bindings::RuntimeFeatureSet& features) {
  if (const AtRuleEntry* entry =
          FindCssName<AtRuleEntry>(kAtRuleEntries, name, kLongestAtRuleName)) {
    return entry->id;
  }
  for (const FlaggedAtRuleEntry& entry : kFlaggedAtRuleEntries) {
    if (features.IsEnabled(entry.feature) &&
        base::EqualsCaseInsensitiveASCII(name, entry.name)) {
      return entry.id;
    }
  }
  return CssAtRuleId::kInvalid;
}

std::string_view CssAtRuleIdToString(CssAtRuleId id) {
  for (const AtRuleEntry& entry : kAtRuleEntries) {
    if (entry.id == id) {
      return entry.name;
    }
  }
  for (const FlaggedAtRuleEntry& entry : kFlaggedAtRuleEntries) {
    if (entry.id == id) {
      return entry.name;
    }
  }
  NOTREACHED();
}

}  // namespace mitto
