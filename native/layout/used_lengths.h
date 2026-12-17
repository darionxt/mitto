// What a box that has been laid out gives for the properties whose resolved
// value is the used one.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc

#ifndef MITTO_LAYOUT_USED_LENGTHS_H_
#define MITTO_LAYOUT_USED_LENGTHS_H_

#include <optional>

#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/computed_value.h"

namespace mitto {

class LayoutBox;
class LayoutObject;

class BoxUsedLengths final : public UsedLengths {
  STACK_ALLOCATED();

 public:
  explicit BoxUsedLengths(const LayoutObject& layout_object)
      : layout_object_(layout_object) {}
  BoxUsedLengths(const BoxUsedLengths&) = delete;
  BoxUsedLengths& operator=(const BoxUsedLengths&) = delete;

  // Whether layout does not have everything yet that Blink goes by for the
  // property, which may be a logical one or a shorthand too.
  bool IsKnownGap(CssPropertyId property) const;

  // UsedLengths.
  std::optional<float> LengthOf(CssPropertyId longhand) const override;

 private:
  // ComputedStyleUtils::ValueForPositionOffset().
  std::optional<float> PositionOffset(CssPropertyId property) const;

  const LayoutObject& layout_object_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_USED_LENGTHS_H_
