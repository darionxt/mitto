// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The value that a shorthand gives a longhand that it resets but does not name.
// For most it is the keyword initial; Blink writes out those of a few, which
// style shows, such as border-image-slice's 100% after `border: none`.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhand.h
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#ifndef MITTO_CSS_CSS_INITIAL_VALUE_H_
#define MITTO_CSS_CSS_INITIAL_VALUE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"

namespace mitto {

scoped_refptr<const CssValue> InitialCssValue(CssPropertyId longhand);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_INITIAL_VALUE_H_
