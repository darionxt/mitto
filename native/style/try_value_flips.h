// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The declarations that carry out the tactics of position-try-fallbacks, which
// mirror the position that the author gave:
// https://drafts.csswg.org/css-anchor-position-1/#propdef-position-try-fallbacks
//
// Upstream: third_party/blink/renderer/core/css/try_value_flips.h
// Upstream: third_party/blink/renderer/core/css/try_value_flips.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc

#ifndef MITTO_STYLE_TRY_VALUE_FLIPS_H_
#define MITTO_STYLE_TRY_VALUE_FLIPS_H_

#include <array>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/try_tactic_transform.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class CssPropertyValueSet;
class CssValue;

class TryValueFlips {
 public:
  TryValueFlips();
  TryValueFlips(const TryValueFlips&) = delete;
  TryValueFlips& operator=(const TryValueFlips&) = delete;
  ~TryValueFlips();

  // The declarations for `tactics`, each with a CssFlipRevertValue, or null
  // where there are none. `writing_mode` is that of the containing block.
  // Tactics that come to the same transform have the same set.
  const CssPropertyValueSet* FlipSet(
      const PositionTryFallback::Tactics& tactics,
      WritingMode writing_mode);

  // `value`, which is that of `from_property`, a physical one, as `transform`
  // turns it. `writing_direction` is the containing block's.
  static scoped_refptr<const CssValue> FlipValue(
      CssPropertyId from_property,
      const CssValue& value,
      const TryTacticTransform& transform,
      WritingDirectionMode writing_direction);

 private:
  // By a transform's index less one.
  std::array<scoped_refptr<const CssPropertyValueSet>,
             TryTacticTransform::kCount>
      flip_sets_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_TRY_VALUE_FLIPS_H_
