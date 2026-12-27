// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Whether two styles have the same value for a property, which a transition
// starts from the change of.
//
// Upstream: third_party/blink/renderer/core/css/css_property_equality.h
// Upstream: third_party/blink/renderer/core/css/css_property_equality.cc

#ifndef MITTO_STYLE_CSS_PROPERTY_EQUALITY_H_
#define MITTO_STYLE_CSS_PROPERTY_EQUALITY_H_

#include "base/memory/scoped_refptr.h"
#include "base/memory/values_equivalent.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/fill_layers.h"

namespace mitto {

class ComputedStyle;
class CssPropertyName;
struct SvgPaint;

// `property` is a custom property or a longhand that is no side of the flow's
// directions, such as margin-inline-start. Lengths of styles with another zoom
// are not the same.
bool PropertiesEqual(const CssPropertyName& property,
                     const ComputedStyle& a,
                     const ComputedStyle& b);

// What the table takes that native/css/style_generator writes.
namespace css_property_equality {

template <typename T>
bool IsSame(const T& a, const T& b) {
  return a == b;
}
template <typename T>
bool IsSame(const T* a, const T* b) {
  return base::ValuesEquivalent(a, b);
}
template <typename T>
bool IsSame(const scoped_refptr<T>& a, const scoped_refptr<T>& b) {
  return base::ValuesEquivalent(a, b);
}
// Two that a URL names are the same, whatever they name.
bool IsSame(const SvgPaint& a, const SvgPaint& b);

// Whether the layers that both have are the same in `property`.
bool HaveSameLayers(const FillLayers& a,
                    const FillLayers& b,
                    FillLayer::Property property);

bool HaveSameComputedValue(CssPropertyId property_id,
                           const ComputedStyle& a,
                           const ComputedStyle& b);

// The table.
bool LonghandsEqual(CssPropertyId property_id,
                    const ComputedStyle& a,
                    const ComputedStyle& b);

}  // namespace css_property_equality

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_PROPERTY_EQUALITY_H_
