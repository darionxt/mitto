// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Values that describe a box: the ratio of aspect-ratio, and the curve of a
// corner that corner-shape gives as superellipse().
//
// Upstream: third_party/blink/renderer/core/css/css_ratio_value.h
// Upstream: third_party/blink/renderer/core/css/css_ratio_value.cc
// Upstream: third_party/blink/renderer/core/css/css_superellipse_value.h
// Upstream: third_party/blink/renderer/core/css/css_superellipse_value.cc

#ifndef MITTO_CSS_CSS_BOX_VALUES_H_
#define MITTO_CSS_CSS_BOX_VALUES_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

// https://drafts.csswg.org/css-values-4/#ratios
class CssRatioValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kRatio; }

  CssRatioValue(scoped_refptr<const CssPrimitiveValue> first,
                scoped_refptr<const CssPrimitiveValue> second);

  // Numbers, but not always of 0 or more: calc() may give less.
  const CssPrimitiveValue& First() const { return *first_; }
  const CssPrimitiveValue& Second() const { return *second_; }

  std::u16string CssText() const override;

 private:
  ~CssRatioValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> first_;
  const scoped_refptr<const CssPrimitiveValue> second_;
};

// https://drafts.csswg.org/css-borders-4/#typedef-corner-shape-value
class CssSuperellipseValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kSuperellipse;
  }

  explicit CssSuperellipseValue(scoped_refptr<const CssPrimitiveValue> param);

  const CssPrimitiveValue& Param() const { return *param_; }

  std::u16string CssText() const override;

 private:
  ~CssSuperellipseValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> param_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_BOX_VALUES_H_
