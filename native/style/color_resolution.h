// Copyright 2022 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_color_mix_value.cc
// Upstream: third_party/blink/renderer/core/css/css_unresolved_color_value.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h
// Upstream: third_party/blink/renderer/core/css/style_color.cc

#ifndef MITTO_STYLE_COLOR_RESOLUTION_H_
#define MITTO_STYLE_COLOR_RESOLUTION_H_

#include "base/memory/stack_allocated.h"
#include "mitto/style/style_color.h"
#include "mitto/style/system_colors.h"

namespace mitto {

class CssToLengthConversionData;
class CssValue;

// What a color's computed value depends on.
struct ColorContext {
  STACK_ALLOCATED();

 public:
  const CssToLengthConversionData& length_resolver;
  const TextLinkColors& text_link_colors;
  // The color scheme of the style.
  bool is_dark = false;
  ContrastTheme contrast_theme = ContrastTheme::kNone;
};

// The computed value of `value`, which parsed as a <color>.
// https://drafts.csswg.org/css-color/#resolving-color-values
StyleColor ResolveColorValue(const CssValue& value,
                             const ColorContext& context);

}  // namespace mitto

#endif  // MITTO_STYLE_COLOR_RESOLUTION_H_
