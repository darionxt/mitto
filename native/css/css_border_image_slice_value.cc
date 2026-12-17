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
// Upstream: third_party/blink/renderer/core/css/css_border_image_slice_value.cc

#include "mitto/css/css_border_image_slice_value.h"

#include <utility>

#include "base/check.h"

namespace mitto {

CssBorderImageSliceValue::CssBorderImageSliceValue(
    scoped_refptr<const CssQuadValue> slices,
    bool fill)
    : CssValue(Type::kBorderImageSlice),
      slices_(std::move(slices)),
      fill_(fill) {
  DCHECK(slices_);
}

CssBorderImageSliceValue::~CssBorderImageSliceValue() = default;

std::u16string CssBorderImageSliceValue::CssText() const {
  return slices_->CssText() + (fill_ ? u" fill" : u"");
}

bool CssBorderImageSliceValue::EqualsSameType(const CssValue& other) const {
  const auto& slice = To<CssBorderImageSliceValue>(other);
  return fill_ == slice.fill_ && *slices_ == *slice.slices_;
}

}  // namespace mitto
