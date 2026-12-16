// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The at-rules that Blink knows, by their names.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_at_rule_id.h
// Upstream: third_party/blink/renderer/core/css/parser/css_at_rule_id.cc

#ifndef MITTO_CSS_CSS_AT_RULE_ID_H_
#define MITTO_CSS_CSS_AT_RULE_ID_H_

#include <string_view>

#include "mitto/bindings/runtime_feature_set.h"

namespace mitto {

enum class CssAtRuleId {
  kInvalid,
  kViewTransition,
  kCharset,
  kFontFace,
  kFontPaletteValues,
  kImport,
  kKeyframes,
  kLayer,
  kMedia,
  kNamespace,
  kPage,
  kPositionTry,
  kProperty,
  kLocation,
  kNavigation,
  kContainer,
  kCounterStyle,
  kScope,
  kStartingStyle,
  kSupports,
  kWebkitKeyframes,
  // Font-feature-values related at-rule ids below:
  kAnnotation,
  kCharacterVariant,
  kFontFeatureValues,
  kOrnaments,
  kStylistic,
  kStyleset,
  kSwash,
  // https://www.w3.org/TR/css-page-3/#syntax-page-selector
  kTopLeftCorner,
  kTopLeft,
  kTopCenter,
  kTopRight,
  kTopRightCorner,
  kBottomLeftCorner,
  kBottomLeft,
  kBottomCenter,
  kBottomRight,
  kBottomRightCorner,
  kLeftTop,
  kLeftMiddle,
  kLeftBottom,
  kRightTop,
  kRightMiddle,
  kRightBottom,
  // CSS Functions and Mixins
  kFunction,
  kMixin,
  kApplyMixin,
  kContents,
  kResult,
  kPrivate,
  kCustomMedia,
};

// The rule that `name`, without its "@", names in any case, or kInvalid if
// there is none with these features.
CssAtRuleId CssAtRuleIdFromName(std::u16string_view name,
                                const bindings::RuntimeFeatureSet& features);

// The name of `id`, which is not kInvalid, without its "@".
std::string_view CssAtRuleIdToString(CssAtRuleId id);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_AT_RULE_ID_H_
