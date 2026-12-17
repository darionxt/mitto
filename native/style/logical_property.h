// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which property one sets that is named by the directions of an element's text,
// or by another name.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_direction_aware_resolver.h
// Upstream: third_party/blink/renderer/core/css/properties/css_direction_aware_resolver.cc
// Upstream: third_party/blink/renderer/platform/text/writing_direction_mode.cc

#ifndef MITTO_STYLE_LOGICAL_PROPERTY_H_
#define MITTO_STYLE_LOGICAL_PROPERTY_H_

#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

// The property that `surrogate`, which must be one, stands for on an element
// with these directions: margin-left for margin-inline-start, say.
CssPropertyId ResolveSurrogate(const CssProperty& surrogate,
                               WritingMode writing_mode,
                               TextDirection direction);

}  // namespace mitto

#endif  // MITTO_STYLE_LOGICAL_PROPERTY_H_
