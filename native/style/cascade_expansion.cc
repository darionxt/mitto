// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_expansion.cc

#include "mitto/style/cascade_expansion.h"

namespace mitto {

CssProperty::Flags FlagsForPropertyFilter(ValidPropertyFilter filter) {
  switch (filter) {
    case ValidPropertyFilter::kNoFilter:
      return 0;
    case ValidPropertyFilter::kCue:
      return CssProperty::kValidForCue;
    case ValidPropertyFilter::kFirstLetter:
      return CssProperty::kValidForFirstLetter;
    case ValidPropertyFilter::kFirstLine:
      return CssProperty::kValidForFirstLine;
    case ValidPropertyFilter::kMarker:
      return CssProperty::kValidForMarker;
    case ValidPropertyFilter::kHighlight:
      return CssProperty::kValidForHighlight;
    case ValidPropertyFilter::kPositionTry:
      return CssProperty::kValidForPositionTry;
    case ValidPropertyFilter::kPageContext:
      return CssProperty::kValidForPageContext;
  }
}

bool IsInAllExpansion(CssPropertyId id,
                      const bindings::RuntimeFeatureSet& features) {
  const CssProperty& property = CssProperty::Get(id);
  return !property.IsShorthand() && !property.Has(CssProperty::kSurrogate) &&
         property.IsAffectedByAll(features);
}

}  // namespace mitto
