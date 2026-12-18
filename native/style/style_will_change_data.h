// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// will-change, but for auto.
//
// Upstream: third_party/blink/renderer/core/style/style_will_change_data.h

#ifndef MITTO_STYLE_STYLE_WILL_CHANGE_DATA_H_
#define MITTO_STYLE_STYLE_WILL_CHANGE_DATA_H_

#include <string>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/style/css_property_bitset.h"

namespace mitto {

class StyleWillChangeData : public base::RefCounted<StyleWillChangeData> {
 public:
  StyleWillChangeData(std::vector<std::u16string> values,
                      CssPropertyBitset longhands);
  StyleWillChangeData(const StyleWillChangeData&) = delete;
  StyleWillChangeData& operator=(const StyleWillChangeData&) = delete;

  bool operator==(const StyleWillChangeData& other) const {
    return values_ == other.values_;
  }

  // As written, also what is no property: `contents`, `scroll-position` and
  // names that nothing has.
  const std::vector<std::u16string>& Values() const { return values_; }
  // The longhands that the values name, or that shorthands among them have.
  const CssPropertyBitset& Longhands() const { return longhands_; }

 private:
  friend class base::RefCounted<StyleWillChangeData>;
  ~StyleWillChangeData();

  const std::vector<std::u16string> values_;
  const CssPropertyBitset longhands_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_WILL_CHANGE_DATA_H_
