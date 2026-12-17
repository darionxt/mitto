// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The axis of the property `rotate`:
// https://drafts.csswg.org/css-transforms-2/#individual-transforms
//
// Upstream: third_party/blink/renderer/core/css/css_axis_value.h

#ifndef MITTO_CSS_CSS_AXIS_VALUE_H_
#define MITTO_CSS_CSS_AXIS_VALUE_H_

#include <array>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssAxisValue final : public CssValue {
 public:
  using Vector = std::array<scoped_refptr<const CssPrimitiveValue>, 3>;

  static bool Is(const CssValue& value) { return value.type() == Type::kAxis; }

  // `name` is x, y or z.
  explicit CssAxisValue(CssValueId name);
  // Three literal numbers that are one of these axes become it.
  explicit CssAxisValue(Vector vector);

  // x, y, z, or kInvalid for another one.
  CssValueId Name() const { return name_; }
  // The x, y and z of a point that the axis goes through.
  const Vector& vector() const { return vector_; }

  std::u16string CssText() const override;

 private:
  ~CssAxisValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  CssValueId name_ = CssValueId::kInvalid;
  Vector vector_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_AXIS_VALUE_H_
