// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The italic letters of mathematics, which `text-transform: math-auto` gives a
// variable of a single letter.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/math_transform.h
// Upstream: third_party/blink/renderer/platform/wtf/text/math_transform.cc

#ifndef MITTO_TEXT_MATH_TRANSFORM_H_
#define MITTO_TEXT_MATH_TRANSFORM_H_

#include "third_party/icu/source/common/unicode/umachine.h"

namespace mitto::text {

// Applies https://w3c.github.io/mathml-core/#italic-mappings, and gives a
// character that has no italic one back as it is.
UChar32 ItalicMathVariant(UChar32 code_point);

}  // namespace mitto::text

#endif  // MITTO_TEXT_MATH_TRANSFORM_H_
