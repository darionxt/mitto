// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/layout/natural_sizing_info.cc

#include "mitto/layout/natural_sizing_info.h"

namespace mitto {

gfx::SizeF ConcreteObjectSize(const NaturalSizingInfo& sizing_info,
                              const gfx::SizeF& default_object_size) {
  const gfx::SizeF& ratio = sizing_info.aspect_ratio;
  const auto width_for = [&ratio](float height) {
    return height * ratio.width() / ratio.height();
  };
  const auto height_for = [&ratio](float width) {
    return width * ratio.height() / ratio.width();
  };
  if (sizing_info.has_width && sizing_info.has_height) {
    return sizing_info.size;
  }
  if (sizing_info.has_width) {
    const float width = sizing_info.size.width();
    return gfx::SizeF(width, ratio.IsEmpty() ? default_object_size.height()
                                             : height_for(width));
  }
  if (sizing_info.has_height) {
    const float height = sizing_info.size.height();
    return gfx::SizeF(
        ratio.IsEmpty() ? default_object_size.width() : width_for(height),
        height);
  }
  if (ratio.IsEmpty()) {
    return default_object_size;
  }
  // The largest of the ratio that the default holds.
  const float solution_width = width_for(default_object_size.height());
  if (solution_width <= default_object_size.width()) {
    return gfx::SizeF(solution_width, default_object_size.height());
  }
  return gfx::SizeF(default_object_size.width(),
                    height_for(default_object_size.width()));
}

}  // namespace mitto
