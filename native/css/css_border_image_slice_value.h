// Copyright (C) 2011 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The value of border-image-slice: the offsets of the slices from the image's
// sides, and whether its middle fills the box.
//
// Upstream: third_party/blink/renderer/core/css/css_border_image_slice_value.h

#ifndef MITTO_CSS_CSS_BORDER_IMAGE_SLICE_VALUE_H_
#define MITTO_CSS_CSS_BORDER_IMAGE_SLICE_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssBorderImageSliceValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kBorderImageSlice;
  }

  CssBorderImageSliceValue(scoped_refptr<const CssQuadValue> slices, bool fill);

  const CssQuadValue& Slices() const { return *slices_; }
  bool Fill() const { return fill_; }

  std::u16string CssText() const override;

 private:
  ~CssBorderImageSliceValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssQuadValue> slices_;
  const bool fill_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_BORDER_IMAGE_SLICE_VALUE_H_
