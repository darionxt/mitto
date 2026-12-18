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
// Copyright 2015 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A computed color: a color, the keyword of a system color with its color,
// currentcolor, or a color function that waits for the value of currentcolor.
//
// Upstream: third_party/blink/renderer/core/css/css_color_channel_keywords.cc
// Upstream: third_party/blink/renderer/core/css/style_color.h
// Upstream: third_party/blink/renderer/core/css/style_color.cc
// Upstream: ui/gfx/color_utils.cc

#ifndef MITTO_STYLE_STYLE_COLOR_H_
#define MITTO_STYLE_STYLE_COLOR_H_

#include <array>
#include <optional>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/calculation_value.h"

namespace mitto {

class CssValue;

class StyleColor {
 public:
  // A channel of a relative color, or null for none. Its percentages are of the
  // channel's range and its keywords the origin color's channels.
  using Channel = scoped_refptr<const CalculationValue>;

  // currentcolor.
  StyleColor();
  explicit StyleColor(const Color& color);
  // A system color.
  StyleColor(const Color& color, CssValueId keyword);
  StyleColor(const StyleColor& other);
  StyleColor(StyleColor&& other);
  StyleColor& operator=(const StyleColor& other);
  StyleColor& operator=(StyleColor&& other);
  ~StyleColor();

  static StyleColor CurrentColor() { return StyleColor(); }

  // The functions of CSS Color, for operands of which one depends on
  // currentcolor.

  // color-mix(), with the place of the result between the two colors, from 0
  // to 1, and what its alpha is multiplied by.
  static StyleColor ColorMix(
      Color::ColorSpace color_interpolation_space,
      Color::HueInterpolationMethod hue_interpolation_method,
      const StyleColor& color1,
      const StyleColor& color2,
      double percentage,
      double alpha_multiplier);
  // A color function with from. `alpha` is nullopt where none is written.
  static StyleColor RelativeColor(const StyleColor& origin_color,
                                  Color::ColorSpace color_interpolation_space,
                                  std::array<Channel, 3> channels,
                                  std::optional<Channel> alpha);
  // alpha(from ...).
  static StyleColor AlphaColor(const StyleColor& origin_color,
                               std::optional<Channel> alpha);
  static StyleColor ContrastColor(const StyleColor& color);

  bool operator==(const StyleColor& other) const;

  bool IsCurrentColor() const { return keyword_ == CssValueId::kCurrentcolor; }
  bool IsUnresolvedColorFunction() const { return !!function_; }
  bool DependsOnCurrentColor() const {
    return IsCurrentColor() || IsUnresolvedColorFunction();
  }
  bool IsAbsoluteColor() const { return !DependsOnCurrentColor(); }
  // The keyword of a system color, or kInvalid.
  CssValueId SystemColorKeyword() const {
    return IsCurrentColor() ? CssValueId::kInvalid : keyword_;
  }
  // Whether it is one, be it deprecated.
  bool IsSystemColor() const {
    return SystemColorKeyword() != CssValueId::kInvalid;
  }

  // The color of one that does not depend on currentcolor.
  const Color& GetColor() const;
  // The color where currentcolor is `current_color`.
  Color Resolve(const Color& current_color) const;

  // The color as a value that computes to it, where a system color is the color
  // that it is here.
  scoped_refptr<const CssValue> ToCssValue() const;

 private:
  class ColorFunction;
  class ColorMixFunction;
  class RelativeColorFunction;
  class AlphaColorFunction;
  class ContrastColorFunction;

  explicit StyleColor(scoped_refptr<const ColorFunction> function);

  // The same as an operand of a function, which takes a system color for its
  // color alone.
  StyleColor AsOperand() const;
  // What the color is inside a function, with no conversion of the result.
  Color ResolveOperand(const Color& current_color) const;

  CssValueId keyword_ = CssValueId::kCurrentcolor;
  Color color_;
  scoped_refptr<const ColorFunction> function_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_COLOR_H_
