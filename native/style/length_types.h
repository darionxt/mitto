// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (c) 2012, Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (c) 2013, Opera Software ASA. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
// 3. Neither the name of Opera Software ASA nor the names of its
//    contributors may be used to endorse or promote products derived
//    from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Lengths that go together: the two of a size or a point, and the four of a
// box.
//
// Upstream: third_party/blink/renderer/platform/geometry/length_box.h
// Upstream: third_party/blink/renderer/platform/geometry/length_point.h
// Upstream: third_party/blink/renderer/platform/geometry/length_size.h

#ifndef MITTO_STYLE_LENGTH_TYPES_H_
#define MITTO_STYLE_LENGTH_TYPES_H_

#include <utility>

#include "mitto/style/length.h"

namespace mitto {

class LengthSize {
 public:
  LengthSize() = default;
  LengthSize(Length width, Length height)
      : width_(std::move(width)), height_(std::move(height)) {}

  bool operator==(const LengthSize& other) const = default;

  const Length& Width() const { return width_; }
  const Length& Height() const { return height_; }

 private:
  Length width_;
  Length height_;
};

class LengthPoint {
 public:
  LengthPoint() = default;
  LengthPoint(Length x, Length y) : x_(std::move(x)), y_(std::move(y)) {}

  bool operator==(const LengthPoint& other) const = default;

  const Length& X() const { return x_; }
  const Length& Y() const { return y_; }

 private:
  Length x_;
  Length y_;
};

class LengthBox {
 public:
  LengthBox();
  LengthBox(Length top, Length right, Length bottom, Length left);
  LengthBox(const LengthBox& other);
  LengthBox(LengthBox&& other);
  LengthBox& operator=(const LengthBox& other);
  LengthBox& operator=(LengthBox&& other);
  ~LengthBox();

  bool operator==(const LengthBox& other) const = default;

  const Length& Top() const { return top_; }
  const Length& Right() const { return right_; }
  const Length& Bottom() const { return bottom_; }
  const Length& Left() const { return left_; }

 private:
  Length top_;
  Length right_;
  Length bottom_;
  Length left_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_LENGTH_TYPES_H_
