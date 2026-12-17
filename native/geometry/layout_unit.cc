// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (c) 2012, Google Inc. All rights reserved.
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

#include "mitto/geometry/layout_unit.h"

#include <ostream>

#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"

namespace mitto {

namespace {

template <unsigned fractional_bits, typename Storage>
std::string FromLayoutUnit(FixedPoint<fractional_bits, Storage> value) {
  // Request full precision, avoid scientific notation. 14 is just enough for a
  // LayoutUnit (8 for the integer part (we can represent just above 30
  // million), plus 6 for the fractional part (1/64)).
  return base::StringPrintf("%.14g", value.ToDouble());
}

}  // namespace

template <unsigned fractional_bits, typename Storage>
std::string FixedPoint<fractional_bits, Storage>::ToString() const {
  if (value_ == Max().RawValue()) {
    return base::StrCat({"Max(", FromLayoutUnit(*this), ")"});
  }
  if (value_ == Min().RawValue()) {
    return base::StrCat({"Min(", FromLayoutUnit(*this), ")"});
  }
  if (value_ == NearlyMax().RawValue()) {
    return base::StrCat({"NearlyMax(", FromLayoutUnit(*this), ")"});
  }
  if (value_ == NearlyMin().RawValue()) {
    return base::StrCat({"NearlyMin(", FromLayoutUnit(*this), ")"});
  }
  return FromLayoutUnit(*this);
}

template <unsigned fractional_bits, typename Storage>
std::ostream& operator<<(std::ostream& stream,
                         const FixedPoint<fractional_bits, Storage>& value) {
  return stream << value.ToString();
}

// Explicit instantiations.
#define INSTANTIATE(fractional_bits, Storage)          \
  template class FixedPoint<fractional_bits, Storage>; \
  template std::ostream& operator<<(                   \
      std::ostream&, const FixedPoint<fractional_bits, Storage>&)

INSTANTIATE(6, int32_t);
INSTANTIATE(16, int32_t);
INSTANTIATE(16, int64_t);

}  // namespace mitto
