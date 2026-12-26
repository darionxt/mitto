// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/font_display.cc

#include "mitto/css/font_display.h"

#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

FontDisplay FontDisplayFromCssValue(const CssValue* value) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(value);
  if (!identifier) {
    return FontDisplay::kAuto;
  }
  switch (identifier->value_id()) {
    case CssValueId::kBlock:
      return FontDisplay::kBlock;
    case CssValueId::kSwap:
      return FontDisplay::kSwap;
    case CssValueId::kFallback:
      return FontDisplay::kFallback;
    case CssValueId::kOptional:
      return FontDisplay::kOptional;
    default:
      return FontDisplay::kAuto;
  }
}

}  // namespace mitto
