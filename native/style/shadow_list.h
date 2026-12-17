// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// The shadows of box-shadow and text-shadow. No shadow is a null list.
//
// Upstream: third_party/blink/renderer/core/style/shadow_data.h
// Upstream: third_party/blink/renderer/core/style/shadow_data.cc
// Upstream: third_party/blink/renderer/core/style/shadow_list.h
// Upstream: third_party/blink/renderer/core/style/shadow_list.cc

#ifndef MITTO_STYLE_SHADOW_LIST_H_
#define MITTO_STYLE_SHADOW_LIST_H_

#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/style/style_color.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

enum class ShadowStyle { kNormal, kInset };

struct ShadowData {
  bool operator==(const ShadowData& other) const = default;

  // How far the shadow goes past the box on each side, where a blur goes as far
  // as Skia draws it.
  gfx::OutsetsF RectOutsets() const;

  gfx::Vector2dF offset;
  // The blur's radius, twice the standard deviation of its Gaussian.
  float blur = 0;
  float spread = 0;
  ShadowStyle style = ShadowStyle::kNormal;
  StyleColor color;
};

class ShadowList : public base::RefCounted<ShadowList> {
 public:
  // `shadows` is not empty.
  explicit ShadowList(std::vector<ShadowData> shadows);
  ShadowList(const ShadowList&) = delete;
  ShadowList& operator=(const ShadowList&) = delete;

  bool operator==(const ShadowList& other) const {
    return shadows_ == other.shadows_;
  }

  // From the one on top.
  const std::vector<ShadowData>& Shadows() const { return shadows_; }

  // The outsets that hold every outer shadow and the box itself.
  gfx::OutsetsF RectOutsetsIncludingOriginal() const;

 private:
  friend class base::RefCounted<ShadowList>;
  ~ShadowList();

  const std::vector<ShadowData> shadows_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_SHADOW_LIST_H_
