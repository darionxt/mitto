// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_will_change_data.h"

#include <utility>

namespace mitto {

StyleWillChangeData::StyleWillChangeData(std::vector<std::u16string> values,
                                         CssPropertyBitset longhands)
    : values_(std::move(values)), longhands_(std::move(longhands)) {}

StyleWillChangeData::~StyleWillChangeData() = default;

}  // namespace mitto
