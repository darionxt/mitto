// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A longhand, or a custom property by its name.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_property_ref.h
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.h
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.cc

#ifndef MITTO_STYLE_CSS_PROPERTY_REF_H_
#define MITTO_STYLE_CSS_PROPERTY_REF_H_

#include <string_view>

#include "base/check.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

// Refers to the name of a custom property, which must outlive it.
class CssPropertyRef {
 public:
  // `id` is that of a property, not kVariable.
  explicit CssPropertyRef(CssPropertyId id) : id_(id) {
    DCHECK(id != CssPropertyId::kInvalid && id != CssPropertyId::kVariable);
  }
  explicit CssPropertyRef(std::u16string_view custom_property_name)
      : id_(CssPropertyId::kVariable),
        custom_property_name_(custom_property_name) {}

  bool operator==(const CssPropertyRef& other) const = default;

  CssPropertyId id() const { return id_; }
  const CssProperty& Get() const { return CssProperty::Get(id_); }
  bool IsCustomProperty() const { return id_ == CssPropertyId::kVariable; }
  std::u16string_view custom_property_name() const {
    return custom_property_name_;
  }

  // Every custom property inherits, as none is registered.
  CssProperty::Flags Flags() const {
    return Get().flags | (IsCustomProperty() ? CssProperty::kInherited : 0);
  }
  bool IsInherited() const { return Flags() & CssProperty::kInherited; }

 private:
  CssPropertyId id_;
  std::u16string_view custom_property_name_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_PROPERTY_REF_H_
