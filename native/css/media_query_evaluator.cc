// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2009 Apple Inc. All rights reserved.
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
// CSS Media Query Evaluator
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2013 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
//
// CSS Media Query
//
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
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
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY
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

#include "mitto/css/media_query_evaluator.h"

#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

#include "base/containers/fixed_flat_set.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_value_clamping.h"

namespace mitto {

namespace {

using Op = MediaQueryOperator;
using EvalFunc = bool (*)(const MediaQueryExpValue&,
                          MediaQueryOperator,
                          const MediaValues&);

// LayoutUnit::Epsilon(): a 64th of a pixel.
constexpr double kLayoutUnitEpsilon = 1.0 / 64;
// Upstream: third_party/blink/renderer/core/css/css_resolution_units.h
// Upstream: third_party/blink/renderer/core/css/media_query_evaluator.cc
constexpr float kCssPixelsPerInch = 96;

// ClampTo<int>(): saturated, and 0 for NaN.
int ClampToInt(double value) {
  return base::saturated_cast<int>(value);
}

bool IsMediaType(const MediaValues& media_values, std::string_view type) {
  return base::EqualsCaseInsensitiveASCII(media_values.media_type, type);
}

// https://w3c.github.io/csswg-drafts/mediaqueries/#false-in-the-negative-range
bool HandleNegativeMediaFeatureValue(Op op) {
  switch (op) {
    case Op::kLe:
    case Op::kLt:
    case Op::kEq:
    case Op::kNone:
      return false;
    case Op::kGt:
    case Op::kGe:
      return true;
  }
  return false;
}

template <typename T>
bool CompareValue(T actual_value, T query_value, Op op) {
  if (query_value < T(0)) {
    return HandleNegativeMediaFeatureValue(op);
  }
  switch (op) {
    case Op::kGe:
      return actual_value >= query_value;
    case Op::kLe:
      return actual_value <= query_value;
    case Op::kEq:
    case Op::kNone:
      return actual_value == query_value;
    case Op::kLt:
      return actual_value < query_value;
    case Op::kGt:
      return actual_value > query_value;
  }
  return false;
}

bool CompareDoubleValue(double actual_value, double query_value, Op op) {
  if (query_value < 0) {
    return HandleNegativeMediaFeatureValue(op);
  }
  switch (op) {
    case Op::kGe:
      return actual_value >= (query_value - kLayoutUnitEpsilon);
    case Op::kLe:
      return actual_value <= (query_value + kLayoutUnitEpsilon);
    case Op::kEq:
    case Op::kNone:
      return std::abs(actual_value - query_value) <= kLayoutUnitEpsilon;
    case Op::kLt:
      return actual_value < query_value;
    case Op::kGt:
      return actual_value > query_value;
  }
  return false;
}

bool CompareAspectRatioValue(const MediaQueryExpValue& value,
                             int width,
                             int height,
                             Op op,
                             const CssLengthResolver& resolver) {
  if (!value.IsRatio()) {
    return false;
  }
  return CompareDoubleValue(
      static_cast<double>(width) * value.Denominator(resolver),
      static_cast<double>(height) * value.Numerator(resolver), op);
}

bool NumberValue(const MediaQueryExpValue& value,
                 float& result,
                 const MediaValues& media_values) {
  if (value.IsNumber()) {
    result = ClampToFloat(
        value.Value(CssFixedLengthResolver(media_values.LengthSizes())));
    return true;
  }
  return false;
}

bool IdIs(const MediaQueryExpValue& value, std::u16string_view id) {
  return value.IsId() && value.Id() == id;
}

bool ColorMediaFeatureEval(const MediaQueryExpValue& value,
                           Op op,
                           const MediaValues& media_values) {
  float number;
  const int bits_per_component = media_values.color_bits_per_component;
  if (value.IsValid()) {
    return NumberValue(value, number, media_values) &&
           CompareValue(bits_per_component, ClampToInt(number), op);
  }
  return bits_per_component != 0;
}

bool ColorIndexMediaFeatureEval(const MediaQueryExpValue& value,
                                Op op,
                                const MediaValues& media_values) {
  // Blink assumes no indexed displays, as Firefox does.
  if (!value.IsValid()) {
    return false;
  }
  float number;
  return NumberValue(value, number, media_values) &&
         CompareValue(0, ClampToInt(number), op);
}

bool MonochromeMediaFeatureEval(const MediaQueryExpValue& value,
                                Op op,
                                const MediaValues& media_values) {
  float number;
  const int bits_per_component = media_values.monochrome_bits_per_component;
  if (value.IsValid()) {
    return NumberValue(value, number, media_values) &&
           CompareValue(bits_per_component, ClampToInt(number), op);
  }
  return bits_per_component != 0;
}

bool DisplayModeMediaFeatureEval(const MediaQueryExpValue& value,
                                 Op,
                                 const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  if (!value.IsId()) {
    return false;
  }
  switch (media_values.display_mode) {
    case MediaDisplayMode::kFullscreen:
      return IdIs(value, u"fullscreen");
    case MediaDisplayMode::kStandalone:
      return IdIs(value, u"standalone");
    case MediaDisplayMode::kMinimalUi:
      return IdIs(value, u"minimal-ui");
    case MediaDisplayMode::kBrowser:
      return IdIs(value, u"browser");
    case MediaDisplayMode::kWindowControlsOverlay:
      return IdIs(value, u"window-controls-overlay");
    case MediaDisplayMode::kTabbed:
      return IdIs(value, u"tabbed");
    case MediaDisplayMode::kPictureInPicture:
      return IdIs(value, u"picture-in-picture");
    case MediaDisplayMode::kUnframed:
      return IdIs(value, u"unframed");
  }
  return false;
}

bool DisplayStateMediaFeatureEval(const MediaQueryExpValue& value,
                                  Op,
                                  const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  if (!value.IsId()) {
    return false;
  }
  const MediaWindowShowState state = media_values.window_show_state;
  if (IdIs(value, u"fullscreen")) {
    return state == MediaWindowShowState::kFullscreen;
  }
  if (IdIs(value, u"maximized")) {
    return state == MediaWindowShowState::kMaximized;
  }
  if (IdIs(value, u"minimized")) {
    return state == MediaWindowShowState::kMinimized;
  }
  return state == MediaWindowShowState::kDefault ||
         state == MediaWindowShowState::kInactive ||
         state == MediaWindowShowState::kNormal;
}

bool ResizableMediaFeatureEval(const MediaQueryExpValue& value,
                               Op,
                               const MediaValues& media_values) {
  const bool resizable = media_values.resizable;
  if (!value.IsValid()) {
    return resizable;
  }
  if (!value.IsId()) {
    return false;
  }
  return (resizable && IdIs(value, u"true")) ||
         (!resizable && IdIs(value, u"false"));
}

bool OrientationEval(const MediaQueryExpValue& value,
                     double width,
                     double height) {
  if (value.IsId()) {
    // A square is portrait.
    if (width > height) {
      return IdIs(value, u"landscape");
    }
    return IdIs(value, u"portrait");
  }
  return height >= 0 && width >= 0;
}

bool OrientationMediaFeatureEval(const MediaQueryExpValue& value,
                                 Op,
                                 const MediaValues& media_values) {
  return OrientationEval(value, media_values.viewport_width,
                         media_values.viewport_height);
}

bool AspectRatioMediaFeatureEval(const MediaQueryExpValue& value,
                                 Op op,
                                 const MediaValues& media_values) {
  if (value.IsValid()) {
    return CompareAspectRatioValue(
        value, static_cast<int>(media_values.viewport_width),
        static_cast<int>(media_values.viewport_height), op,
        CssFixedLengthResolver(media_values.LengthSizes()));
  }
  return true;
}

bool DeviceAspectRatioMediaFeatureEval(const MediaQueryExpValue& value,
                                       Op op,
                                       const MediaValues& media_values) {
  if (value.IsValid()) {
    return CompareAspectRatioValue(
        value, media_values.device_width, media_values.device_height, op,
        CssFixedLengthResolver(media_values.LengthSizes()));
  }
  return true;
}

bool DynamicRangeMediaFeatureEval(const MediaQueryExpValue& value,
                                  Op,
                                  const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  if (IdIs(value, u"standard")) {
    return true;
  }
  return IdIs(value, u"high") && media_values.device_supports_hdr;
}

bool EvalResolution(const MediaQueryExpValue& value,
                    Op op,
                    const MediaValues& media_values) {
  // Only screen and print match.
  float actual_resolution = 0;
  if (IsMediaType(media_values, "screen")) {
    actual_resolution = ClampToFloat(media_values.device_pixel_ratio);
  } else if (IsMediaType(media_values, "print")) {
    // Printing takes 300 dpi, as Blink does.
    actual_resolution = 300 / kCssPixelsPerInch;
  }
  if (!value.IsValid()) {
    return actual_resolution != 0;
  }
  const CssFixedLengthResolver resolver(media_values.LengthSizes());
  if (value.IsNumber()) {
    return CompareValue(actual_resolution, ClampToFloat(value.Value(resolver)),
                        op);
  }
  if (!value.IsResolution()) {
    return false;
  }
  // Resolutions are in dppx, their canonical unit.
  const float value_in_dppx = ClampToFloat(value.Value(resolver));
  if (value.IsDotsPerCentimeter()) {
    // dpcm compares to two decimal places.
    return CompareValue(
        std::floor(static_cast<float>(0.5 + 100 * actual_resolution)) / 100,
        std::floor(static_cast<float>(0.5 + 100 * value_in_dppx)) / 100, op);
  }
  return CompareValue(actual_resolution, value_in_dppx, op);
}

bool DevicePixelRatioMediaFeatureEval(const MediaQueryExpValue& value,
                                      Op op,
                                      const MediaValues& media_values) {
  return (!value.IsValid() || value.IsNumber()) &&
         EvalResolution(value, op, media_values);
}

bool ResolutionMediaFeatureEval(const MediaQueryExpValue& value,
                                Op op,
                                const MediaValues& media_values) {
  return (!value.IsValid() || value.IsResolution()) &&
         EvalResolution(value, op, media_values);
}

bool GridMediaFeatureEval(const MediaQueryExpValue& value,
                          Op op,
                          const MediaValues& media_values) {
  // A bitmap device: (grid: 0) matches.
  float number;
  if (value.IsValid() && NumberValue(value, number, media_values)) {
    return CompareValue(ClampToInt(number), 0, op);
  }
  return false;
}

bool ComputeLength(const MediaQueryExpValue& value,
                   const CssLengthResolver& resolver,
                   bool strict_mode,
                   double& result) {
  if (value.IsNumber()) {
    result = ClampToInt(value.Value(resolver));
    return !strict_mode || !result;
  }
  if (value.IsValue()) {
    result = value.Value(resolver);
    return true;
  }
  return false;
}

bool ComputeLengthAndCompare(const MediaQueryExpValue& value,
                             Op op,
                             const MediaValues& media_values,
                             double compare_to_value) {
  double length;
  return ComputeLength(value,
                       CssFixedLengthResolver(media_values.LengthSizes()),
                       media_values.strict_mode, length) &&
         CompareDoubleValue(compare_to_value, length, op);
}

bool DeviceHeightMediaFeatureEval(const MediaQueryExpValue& value,
                                  Op op,
                                  const MediaValues& media_values) {
  if (value.IsValid()) {
    return ComputeLengthAndCompare(value, op, media_values,
                                   media_values.device_height);
  }
  return true;
}

bool DeviceWidthMediaFeatureEval(const MediaQueryExpValue& value,
                                 Op op,
                                 const MediaValues& media_values) {
  if (value.IsValid()) {
    return ComputeLengthAndCompare(value, op, media_values,
                                   media_values.device_width);
  }
  return true;
}

bool HeightMediaFeatureEval(const MediaQueryExpValue& value,
                            Op op,
                            const MediaValues& media_values) {
  const double height = media_values.viewport_height;
  if (value.IsValid()) {
    return ComputeLengthAndCompare(value, op, media_values, height);
  }
  return height != 0;
}

bool WidthMediaFeatureEval(const MediaQueryExpValue& value,
                           Op op,
                           const MediaValues& media_values) {
  const double width = media_values.viewport_width;
  if (value.IsValid()) {
    return ComputeLengthAndCompare(value, op, media_values, width);
  }
  return width != 0;
}

// The min- and max- prefixes compare as >= and <=.
template <EvalFunc Func, Op PrefixOp>
bool Prefixed(const MediaQueryExpValue& value,
              Op,
              const MediaValues& media_values) {
  return Func(value, PrefixOp, media_values);
}

bool Transform3dMediaFeatureEval(const MediaQueryExpValue& value,
                                 Op op,
                                 const MediaValues& media_values) {
  const bool three_d_enabled = media_values.three_d_enabled;
  if (value.IsValid()) {
    float number;
    return NumberValue(value, number, media_values) &&
           CompareValue(three_d_enabled ? 1 : 0, ClampToInt(number), op);
  }
  return three_d_enabled;
}

bool HoverMediaFeatureEval(const MediaQueryExpValue& value,
                           Op,
                           const MediaValues& media_values) {
  const int hover = media_values.primary_hover_type;
  if (!value.IsValid()) {
    return hover != kHoverTypeNone;
  }
  if (!value.IsId()) {
    return false;
  }
  return (hover == kHoverTypeNone && IdIs(value, u"none")) ||
         (hover == kHoverTypeHover && IdIs(value, u"hover"));
}

bool AnyHoverMediaFeatureEval(const MediaQueryExpValue& value,
                              Op,
                              const MediaValues& media_values) {
  const int available_hover_types = media_values.available_hover_types;
  if (!value.IsValid()) {
    return available_hover_types & ~kHoverTypeNone;
  }
  if (!value.IsId()) {
    return false;
  }
  if (IdIs(value, u"none")) {
    return available_hover_types & kHoverTypeNone;
  }
  return available_hover_types & kHoverTypeHover;
}

bool PointerMediaFeatureEval(const MediaQueryExpValue& value,
                             Op,
                             const MediaValues& media_values) {
  const int pointer = media_values.primary_pointer_type;
  if (!value.IsValid()) {
    return pointer != kPointerTypeNone;
  }
  if (!value.IsId()) {
    return false;
  }
  return (pointer == kPointerTypeNone && IdIs(value, u"none")) ||
         (pointer == kPointerTypeCoarse && IdIs(value, u"coarse")) ||
         (pointer == kPointerTypeFine && IdIs(value, u"fine"));
}

bool AnyPointerMediaFeatureEval(const MediaQueryExpValue& value,
                                Op,
                                const MediaValues& media_values) {
  const int available_pointers = media_values.available_pointer_types;
  if (!value.IsValid()) {
    return available_pointers & ~kPointerTypeNone;
  }
  if (!value.IsId()) {
    return false;
  }
  if (IdIs(value, u"coarse")) {
    return available_pointers & kPointerTypeCoarse;
  }
  if (IdIs(value, u"fine")) {
    return available_pointers & kPointerTypeFine;
  }
  return available_pointers & kPointerTypeNone;
}

// "no-preference" against a setting that is on or off.
bool PreferenceEval(const MediaQueryExpValue& value, bool setting) {
  if (!value.IsValid()) {
    return setting;
  }
  if (!value.IsId()) {
    return false;
  }
  return IdIs(value, u"no-preference") ^ setting;
}

bool PrefersReducedMotionMediaFeatureEval(const MediaQueryExpValue& value,
                                          Op,
                                          const MediaValues& media_values) {
  return PreferenceEval(value, media_values.prefers_reduced_motion);
}

bool PrefersReducedDataMediaFeatureEval(const MediaQueryExpValue& value,
                                        Op,
                                        const MediaValues& media_values) {
  return PreferenceEval(value, media_values.prefers_reduced_data);
}

bool PrefersReducedTransparencyMediaFeatureEval(
    const MediaQueryExpValue& value,
    Op,
    const MediaValues& media_values) {
  return PreferenceEval(value, media_values.prefers_reduced_transparency);
}

bool ScanMediaFeatureEval(const MediaQueryExpValue& value,
                          Op,
                          const MediaValues& media_values) {
  // Scan applies only to tv, which is taken to be progressive.
  if (!IsMediaType(media_values, "tv")) {
    return false;
  }
  if (!value.IsValid()) {
    return true;
  }
  return IdIs(value, u"progressive");
}

bool ColorGamutMediaFeatureEval(const MediaQueryExpValue& value,
                                Op,
                                const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  if (!value.IsId()) {
    return false;
  }
  switch (media_values.color_gamut) {
    case MediaColorGamut::kSrgb:
      return IdIs(value, u"srgb");
    case MediaColorGamut::kP3:
      return IdIs(value, u"srgb") || IdIs(value, u"p3");
    case MediaColorGamut::kBt2020:
      return IdIs(value, u"srgb") || IdIs(value, u"p3") ||
             IdIs(value, u"rec2020");
  }
  return false;
}

bool PrefersColorSchemeMediaFeatureEval(const MediaQueryExpValue& value,
                                        Op,
                                        const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  if (!value.IsId()) {
    return false;
  }
  return (media_values.preferred_color_scheme == MediaColorScheme::kDark &&
          IdIs(value, u"dark")) ||
         (media_values.preferred_color_scheme == MediaColorScheme::kLight &&
          IdIs(value, u"light"));
}

bool PrefersContrastMediaFeatureEval(const MediaQueryExpValue& value,
                                     Op,
                                     const MediaValues& media_values) {
  const MediaContrast contrast = media_values.preferred_contrast;
  if (!value.IsValid()) {
    return contrast != MediaContrast::kNoPreference;
  }
  if (!value.IsId()) {
    return false;
  }
  if (IdIs(value, u"more")) {
    return contrast == MediaContrast::kMore;
  }
  if (IdIs(value, u"less")) {
    return contrast == MediaContrast::kLess;
  }
  if (IdIs(value, u"no-preference")) {
    return contrast == MediaContrast::kNoPreference;
  }
  return contrast == MediaContrast::kCustom;
}

bool ForcedColorsMediaFeatureEval(const MediaQueryExpValue& value,
                                  Op,
                                  const MediaValues& media_values) {
  const bool forced_colors = media_values.forced_colors;
  if (!value.IsValid()) {
    return forced_colors;
  }
  if (!value.IsId()) {
    return false;
  }
  return (!forced_colors && IdIs(value, u"none")) ||
         (forced_colors && IdIs(value, u"active"));
}

bool NavigationControlsMediaFeatureEval(const MediaQueryExpValue& value,
                                        Op,
                                        const MediaValues& media_values) {
  const bool back_button = media_values.navigation_controls_back_button;
  if (!value.IsValid()) {
    return back_button;
  }
  if (!value.IsId()) {
    return false;
  }
  return (!back_button && IdIs(value, u"none")) ||
         (back_button && IdIs(value, u"back-button"));
}

bool ViewportSegmentsEval(const MediaQueryExpValue& value,
                          Op op,
                          int segments,
                          const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  float number;
  return NumberValue(value, number, media_values) &&
         CompareValue(segments, ClampToInt(number), op);
}

bool HorizontalViewportSegmentsMediaFeatureEval(
    const MediaQueryExpValue& value,
    Op op,
    const MediaValues& media_values) {
  return ViewportSegmentsEval(
      value, op, media_values.horizontal_viewport_segments, media_values);
}

bool VerticalViewportSegmentsMediaFeatureEval(const MediaQueryExpValue& value,
                                              Op op,
                                              const MediaValues& media_values) {
  return ViewportSegmentsEval(
      value, op, media_values.vertical_viewport_segments, media_values);
}

bool OverflowInlineMediaFeatureEval(const MediaQueryExpValue& value,
                                    Op,
                                    const MediaValues& media_values) {
  const bool can_scroll = !IsMediaType(media_values, "print");
  if (!value.IsValid()) {
    return can_scroll;
  }
  if (IdIs(value, u"none")) {
    return !can_scroll;
  }
  return can_scroll;
}

bool OverflowBlockMediaFeatureEval(const MediaQueryExpValue& value,
                                   Op,
                                   const MediaValues& media_values) {
  const bool can_scroll = !IsMediaType(media_values, "print");
  if (!value.IsValid()) {
    return true;
  }
  if (IdIs(value, u"none")) {
    return false;
  }
  if (IdIs(value, u"scroll")) {
    return can_scroll;
  }
  return !can_scroll;
}

bool DevicePostureMediaFeatureEval(const MediaQueryExpValue& value,
                                   Op,
                                   const MediaValues& media_values) {
  if (!value.IsValid()) {
    return true;
  }
  if (IdIs(value, u"continuous")) {
    return media_values.device_posture == MediaDevicePosture::kContinuous;
  }
  return media_values.device_posture == MediaDevicePosture::kFolded;
}

bool UpdateMediaFeatureEval(const MediaQueryExpValue& value,
                            Op,
                            const MediaValues& media_values) {
  const bool can_update = !IsMediaType(media_values, "print");
  if (!value.IsValid()) {
    return can_update;
  }
  if (IdIs(value, u"none")) {
    return !can_update;
  }
  if (IdIs(value, u"slow")) {
    return can_update && media_values.update == MediaUpdate::kSlow;
  }
  return can_update && media_values.update == MediaUpdate::kFast;
}

bool InvertedColorsMediaFeatureEval(const MediaQueryExpValue& value,
                                    Op,
                                    const MediaValues& media_values) {
  if (!value.IsValid()) {
    return media_values.inverted_colors;
  }
  if (!value.IsId()) {
    return false;
  }
  return IdIs(value, u"none") != media_values.inverted_colors;
}

bool ScriptingMediaFeatureEval(const MediaQueryExpValue& value,
                               Op,
                               const MediaValues& media_values) {
  if (!value.IsValid()) {
    return media_values.scripting == MediaScripting::kEnabled;
  }
  if (!value.IsId()) {
    return false;
  }
  if (IdIs(value, u"none")) {
    return media_values.scripting == MediaScripting::kNone;
  }
  if (IdIs(value, u"initial-only")) {
    return media_values.scripting == MediaScripting::kInitialOnly;
  }
  return media_values.scripting == MediaScripting::kEnabled;
}

struct FeatureFunction {
  std::u16string_view name;
  EvalFunc func;
};

// As Blink's CSS_MEDIAQUERY_NAMES_FOR_EACH_MEDIAFEATURE.
constexpr FeatureFunction kFeatureFunctions[] = {
    {u"color", ColorMediaFeatureEval},
    {u"color-gamut", ColorGamutMediaFeatureEval},
    {u"grid", GridMediaFeatureEval},
    {u"monochrome", MonochromeMediaFeatureEval},
    {u"height", HeightMediaFeatureEval},
    {u"hover", HoverMediaFeatureEval},
    {u"width", WidthMediaFeatureEval},
    {u"orientation", OrientationMediaFeatureEval},
    {u"aspect-ratio", AspectRatioMediaFeatureEval},
    {u"device-aspect-ratio", DeviceAspectRatioMediaFeatureEval},
    {u"-webkit-device-pixel-ratio", DevicePixelRatioMediaFeatureEval},
    {u"device-height", DeviceHeightMediaFeatureEval},
    {u"device-width", DeviceWidthMediaFeatureEval},
    {u"display-mode", DisplayModeMediaFeatureEval},
    {u"display-state", DisplayStateMediaFeatureEval},
    {u"resizable", ResizableMediaFeatureEval},
    {u"max-color", Prefixed<ColorMediaFeatureEval, Op::kLe>},
    {u"max-aspect-ratio", Prefixed<AspectRatioMediaFeatureEval, Op::kLe>},
    {u"max-device-aspect-ratio",
     Prefixed<DeviceAspectRatioMediaFeatureEval, Op::kLe>},
    {u"-webkit-max-device-pixel-ratio",
     Prefixed<DevicePixelRatioMediaFeatureEval, Op::kLe>},
    {u"max-device-height", Prefixed<DeviceHeightMediaFeatureEval, Op::kLe>},
    {u"max-device-width", Prefixed<DeviceWidthMediaFeatureEval, Op::kLe>},
    {u"max-height", Prefixed<HeightMediaFeatureEval, Op::kLe>},
    {u"max-monochrome", Prefixed<MonochromeMediaFeatureEval, Op::kLe>},
    {u"max-width", Prefixed<WidthMediaFeatureEval, Op::kLe>},
    {u"max-resolution", Prefixed<ResolutionMediaFeatureEval, Op::kLe>},
    {u"min-color", Prefixed<ColorMediaFeatureEval, Op::kGe>},
    {u"min-aspect-ratio", Prefixed<AspectRatioMediaFeatureEval, Op::kGe>},
    {u"min-device-aspect-ratio",
     Prefixed<DeviceAspectRatioMediaFeatureEval, Op::kGe>},
    {u"-webkit-min-device-pixel-ratio",
     Prefixed<DevicePixelRatioMediaFeatureEval, Op::kGe>},
    {u"min-device-height", Prefixed<DeviceHeightMediaFeatureEval, Op::kGe>},
    {u"min-device-width", Prefixed<DeviceWidthMediaFeatureEval, Op::kGe>},
    {u"min-height", Prefixed<HeightMediaFeatureEval, Op::kGe>},
    {u"min-monochrome", Prefixed<MonochromeMediaFeatureEval, Op::kGe>},
    {u"min-width", Prefixed<WidthMediaFeatureEval, Op::kGe>},
    {u"min-resolution", Prefixed<ResolutionMediaFeatureEval, Op::kGe>},
    {u"pointer", PointerMediaFeatureEval},
    {u"any-pointer", AnyPointerMediaFeatureEval},
    {u"any-hover", AnyHoverMediaFeatureEval},
    {u"-webkit-transform-3d", Transform3dMediaFeatureEval},
    {u"scan", ScanMediaFeatureEval},
    {u"color-index", ColorIndexMediaFeatureEval},
    {u"max-color-index", Prefixed<ColorIndexMediaFeatureEval, Op::kLe>},
    {u"min-color-index", Prefixed<ColorIndexMediaFeatureEval, Op::kGe>},
    {u"resolution", ResolutionMediaFeatureEval},
    {u"prefers-color-scheme", PrefersColorSchemeMediaFeatureEval},
    {u"prefers-contrast", PrefersContrastMediaFeatureEval},
    {u"prefers-reduced-motion", PrefersReducedMotionMediaFeatureEval},
    {u"prefers-reduced-data", PrefersReducedDataMediaFeatureEval},
    {u"prefers-reduced-transparency",
     PrefersReducedTransparencyMediaFeatureEval},
    {u"forced-colors", ForcedColorsMediaFeatureEval},
    {u"navigation-controls", NavigationControlsMediaFeatureEval},
    {u"horizontal-viewport-segments",
     HorizontalViewportSegmentsMediaFeatureEval},
    {u"vertical-viewport-segments", VerticalViewportSegmentsMediaFeatureEval},
    {u"overflow-inline", OverflowInlineMediaFeatureEval},
    {u"overflow-block", OverflowBlockMediaFeatureEval},
    {u"device-posture", DevicePostureMediaFeatureEval},
    {u"update", UpdateMediaFeatureEval},
    {u"inverted-colors", InvertedColorsMediaFeatureEval},
    {u"scripting", ScriptingMediaFeatureEval},
    {u"dynamic-range", DynamicRangeMediaFeatureEval},
    // Chrome makes no distinction between the two.
    {u"video-dynamic-range", DynamicRangeMediaFeatureEval},
};

bool TypesMatch(const CssNumericLiteralValue& a,
                const CssNumericLiteralValue& b) {
  return (a.IsNumber() && b.IsNumber()) ||
         (a.IsPercentage() && b.IsPercentage()) ||
         (a.IsLength() && b.IsLength()) || (a.IsAngle() && b.IsAngle()) ||
         (a.IsTime() && b.IsTime()) || (a.IsResolution() && b.IsResolution());
}

Op ReverseOperator(Op op) {
  switch (op) {
    case Op::kNone:
    case Op::kEq:
      return op;
    case Op::kLt:
      return Op::kGt;
    case Op::kLe:
      return Op::kGe;
    case Op::kGt:
      return Op::kLt;
    case Op::kGe:
      return Op::kLe;
  }
  return op;
}

// Whether `matches` holds for each bound of a feature, which is called with its
// value and how the feature compares with it.
template <typename Matches>
KleeneValue EvalBounds(const MediaQueryExpBounds& bounds, Matches matches) {
  bool result = true;
  if (!bounds.IsRange() || bounds.right.IsValid()) {
    result &= matches(bounds.right.value, bounds.right.op);
  }
  if (bounds.left.IsValid()) {
    result &= matches(bounds.left.value, ReverseOperator(bounds.left.op));
  }
  return result ? KleeneValue::kTrue : KleeneValue::kFalse;
}

KleeneValue ApplyRestrictor(MediaQuery::RestrictorType restrictor,
                            KleeneValue value) {
  if (restrictor == MediaQuery::RestrictorType::kNot &&
      value != KleeneValue::kUnknown) {
    return value == KleeneValue::kFalse ? KleeneValue::kTrue
                                        : KleeneValue::kFalse;
  }
  return value;
}

// MediaQueryExp::IsViewportDependent(), with the features that Blink names
// there and no others, so without min-resolution and max-resolution.
// Upstream: third_party/blink/renderer/core/css/media_query_exp.cc
bool IsViewportDependent(std::u16string_view feature) {
  static constexpr auto kFeatures =
      base::MakeFixedFlatSet<std::u16string_view>({
          u"-webkit-device-pixel-ratio",
          u"-webkit-max-device-pixel-ratio",
          u"-webkit-min-device-pixel-ratio",
          u"aspect-ratio",
          u"height",
          u"max-aspect-ratio",
          u"max-height",
          u"max-width",
          u"min-aspect-ratio",
          u"min-height",
          u"min-width",
          u"orientation",
          u"resolution",
          u"width",
      });
  return kFeatures.contains(feature);
}

// Notes whether a value asks for the viewport's size, or for the container's,
// which is the viewport in a media query.
class ViewportUnitFinder final : public CssLengthResolver {
 public:
  ViewportUnitFinder() : CssLengthResolver(/*zoom=*/1) {}

  bool found() const { return found_; }

 private:
  double FontRelativeSize(CssUnit) const override { return 1; }
  double ViewportWidth(Viewport) const override { return Found(); }
  double ViewportHeight(Viewport) const override { return Found(); }
  double ContainerWidth() const override { return Found(); }
  double ContainerHeight() const override { return Found(); }
  bool IsHorizontalWritingMode() const override { return true; }

  double Found() const {
    found_ = true;
    return 1;
  }

  mutable bool found_ = false;
};

// MediaQueryExp::GetUnitFlags(), for the units of the viewport.
bool HasViewportUnits(const MediaQueryExpBounds& bounds) {
  ViewportUnitFinder finder;
  for (const MediaQueryExpValue* value :
       {&bounds.left.value, &bounds.right.value}) {
    if (value->IsValue()) {
      value->Value(finder);
    } else if (value->IsRatio()) {
      value->Numerator(finder);
      value->Denominator(finder);
    }
  }
  return finder.found();
}

}  // namespace

MediaQueryEvaluator::MediaQueryEvaluator(const MediaValues& media_values,
                                         MediaQueryResultFlags* result_flags)
    : media_values_(media_values), result_flags_(result_flags) {}

MediaQueryEvaluator::~MediaQueryEvaluator() = default;

bool MediaQueryEvaluator::MediaTypeMatch(
    const std::u16string& media_type) const {
  return media_type.empty() ||
         base::EqualsCaseInsensitiveASCII(media_type, u"all") ||
         base::EqualsCaseInsensitiveASCII(
             media_type, base::ASCIIToUTF16(media_values_->media_type));
}

KleeneValue MediaQueryEvaluator::Eval(const MediaQuery& query) const {
  if (!MediaTypeMatch(query.MediaType())) {
    return ApplyRestrictor(query.Restrictor(), KleeneValue::kFalse);
  }
  if (!query.ExpNode()) {
    return ApplyRestrictor(query.Restrictor(), KleeneValue::kTrue);
  }
  return ApplyRestrictor(query.Restrictor(), Eval(*query.ExpNode()));
}

bool MediaQueryEvaluator::Eval(const MediaQuerySet& query_set) const {
  const auto& queries = query_set.Queries();
  if (queries.empty()) {
    return true;
  }
  KleeneValue result = KleeneValue::kFalse;
  for (size_t i = 0; i < queries.size() && result != KleeneValue::kTrue; ++i) {
    result = Eval(*queries[i]);
  }
  return result == KleeneValue::kTrue;
}

KleeneValue MediaQueryEvaluator::Eval(const ConditionalExpNode& node) const {
  class Visitor final : public ConditionalExpNodeVisitor {
   public:
    explicit Visitor(const MediaQueryEvaluator& evaluator)
        : evaluator_(evaluator) {}

    KleeneValue EvaluateFeature(const MediaQueryExp& exp) override {
      return evaluator_->EvalFeature(exp);
    }

   private:
    const raw_ref<const MediaQueryEvaluator> evaluator_;
  };
  Visitor visitor(*this);
  return node.Evaluate(visitor);
}

KleeneValue MediaQueryEvaluator::EvalFeature(const MediaQueryExp& exp) const {
  EvalFunc func = nullptr;
  for (const FeatureFunction& entry : kFeatureFunctions) {
    if (entry.name == exp.feature) {
      func = entry.func;
      break;
    }
  }
  if (!func) {
    return KleeneValue::kFalse;
  }
  if (result_flags_) {
    result_flags_->is_viewport_dependent |= IsViewportDependent(exp.feature);
    result_flags_->has_viewport_units |= HasViewportUnits(exp.bounds);
  }
  return EvalBounds(exp.bounds, [&](const MediaQueryExpValue& value, Op op) {
    return func(value, op, *media_values_);
  });
}

// static
KleeneValue MediaQueryEvaluator::EvalContainerSize(
    const MediaQueryExp& exp,
    const ContainerSizeValues& size,
    const CssLengthResolver& resolver) {
  std::u16string_view name = exp.feature;
  // The min- and max- prefixes compare as >= and <=.
  Op prefix_op = Op::kNone;
  if (name.starts_with(u"min-")) {
    prefix_op = Op::kGe;
    name.remove_prefix(4);
  } else if (name.starts_with(u"max-")) {
    prefix_op = Op::kLe;
    name.remove_prefix(4);
  }

  if (name == u"aspect-ratio" || name == u"orientation") {
    if (!size.width || !size.height) {
      return KleeneValue::kUnknown;
    }
    const bool is_orientation = name == u"orientation";
    return EvalBounds(exp.bounds, [&](const MediaQueryExpValue& value, Op op) {
      if (is_orientation) {
        return OrientationEval(value, *size.width, *size.height);
      }
      // It is there without a value to compare it with.
      return !value.IsValid() ||
             CompareAspectRatioValue(value, static_cast<int>(*size.width),
                                     static_cast<int>(*size.height),
                                     prefix_op == Op::kNone ? op : prefix_op,
                                     resolver);
    });
  }

  const bool is_width =
      name == u"width" ||
      name == (size.is_horizontal ? u"inline-size" : u"block-size");
  const std::optional<double>& length = is_width ? size.width : size.height;
  if (!length) {
    return KleeneValue::kUnknown;
  }
  return EvalBounds(exp.bounds, [&](const MediaQueryExpValue& value, Op op) {
    if (!value.IsValid()) {
      return *length != 0;
    }
    double query_length;
    return ComputeLength(value, resolver, size.strict_mode, query_length) &&
           CompareDoubleValue(*length, query_length,
                              prefix_op == Op::kNone ? op : prefix_op);
  });
}

// static
KleeneValue MediaQueryEvaluator::EvalStyleRange(const CssValue& reference,
                                                const CssValue& query,
                                                MediaQueryOperator op,
                                                bool is_reversed) {
  const auto* const reference_number =
      DynamicTo<CssNumericLiteralValue>(&reference);
  const auto* const query_number = DynamicTo<CssNumericLiteralValue>(&query);
  // Blink has no answer for a calculation with a percentage, whose value only
  // layout knows.
  if (!reference_number || !query_number) {
    return KleeneValue::kFalse;
  }
  // Zero is any length too.
  const auto is_zero_for = [](const CssNumericLiteralValue& zero,
                              const CssNumericLiteralValue& length) {
    return zero.IsNumber() && zero.DoubleValue() == 0 && length.IsLength();
  };
  if (!TypesMatch(*reference_number, *query_number) &&
      !is_zero_for(*reference_number, *query_number) &&
      !is_zero_for(*query_number, *reference_number)) {
    return KleeneValue::kFalse;
  }
  return CompareDoubleValue(reference_number->DoubleValue(),
                            query_number->DoubleValue(),
                            is_reversed ? ReverseOperator(op) : op)
             ? KleeneValue::kTrue
             : KleeneValue::kFalse;
}

}  // namespace mitto
