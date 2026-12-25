// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The value that a tactic of position-try-fallbacks gives a property: that of
// another one as it would be without the tactic, as revert-layer finds it,
// turned the way the tactic goes. Nobody can write one.
//
// Upstream: third_party/blink/renderer/core/css/css_flip_revert_value.h
// Upstream: third_party/blink/renderer/core/css/css_flip_revert_value.cc

#ifndef MITTO_STYLE_CSS_FLIP_REVERT_VALUE_H_
#define MITTO_STYLE_CSS_FLIP_REVERT_VALUE_H_

#include <string>

#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/try_tactic_transform.h"

namespace mitto {

class CssFlipRevertValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kFlipRevert;
  }

  CssFlipRevertValue(CssPropertyId property_id, TryTacticTransform transform);

  CssPropertyId property_id() const { return property_id_; }
  TryTacticTransform transform() const { return transform_; }

  // For debugging alone, as no page sees one.
  std::u16string CssText() const override;

 private:
  ~CssFlipRevertValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssPropertyId property_id_;
  const TryTacticTransform transform_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_FLIP_REVERT_VALUE_H_
