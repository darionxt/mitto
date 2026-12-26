// Copyright (C) 2002, 2003 The Karbon Developers
// Copyright (C) 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2013 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2010, 2012. All rights reserved.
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
// SVG's path data, as the `d` attribute and CSS's path() have it, and the
// numbers of SVG's attributes: https://svgwg.org/svg2-draft/paths.html
//
// Upstream: third_party/blink/renderer/core/svg/svg_parser_utilities.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_data.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_utilities.h

#ifndef MITTO_CSS_SVG_PATH_H_
#define MITTO_CSS_SVG_PATH_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mitto {

// Which spaces ParseSvgNumber() takes with a number. The trailing ones go with
// a comma among them.
enum SvgWhitespaceMode {
  kAllowLeadingWhitespace = 1,
  kAllowTrailingWhitespace = 2,
  kAllowLeadingAndTrailingWhitespace = 3,
};

// Takes SVG's spaces from the start of `value`, and SkipSvgSpacesOrComma() one
// comma among them too.
void SkipSvgSpaces(std::u16string_view& value);
void SkipSvgSpacesOrComma(std::u16string_view& value);

// A number from the start of `value`, which it then starts after, in Blink's
// arithmetic of floats.
bool ParseSvgNumber(std::u16string_view& value,
                    float& number,
                    int mode = kAllowLeadingAndTrailingWhitespace);

// A command of a path. From kMoveToAbs on, an even value is a command whose
// points are absolute, and the next one the same with relative points.
enum class SvgPathCommand : uint8_t {
  kUnknown = 0,
  kClosePath = 1,
  kMoveToAbs = 2,
  kMoveToRel = 3,
  kLineToAbs = 4,
  kLineToRel = 5,
  kCurveToCubicAbs = 6,
  kCurveToCubicRel = 7,
  kCurveToQuadraticAbs = 8,
  kCurveToQuadraticRel = 9,
  kArcAbs = 10,
  kArcRel = 11,
  kLineToHorizontalAbs = 12,
  kLineToHorizontalRel = 13,
  kLineToVerticalAbs = 14,
  kLineToVerticalRel = 15,
  kCurveToCubicSmoothAbs = 16,
  kCurveToCubicSmoothRel = 17,
  kCurveToQuadraticSmoothAbs = 18,
  kCurveToQuadraticSmoothRel = 19,
};

bool IsRelative(SvgPathCommand command);
// The same command with absolute points.
SvgPathCommand AbsoluteCommand(SvgPathCommand command);
// Whether a command is a horizontal or a vertical line, which a number is
// enough for.
bool IsOneAxis(SvgPathCommand command);

struct SvgPathPoint {
  bool operator==(const SvgPathPoint&) const = default;

  float x = 0;
  float y = 0;
};

// The radii of an arc are its first point, and its angle the second's x.
struct SvgPathSegment {
  bool operator==(const SvgPathSegment&) const = default;

  SvgPathCommand command = SvgPathCommand::kUnknown;
  SvgPathPoint target;
  SvgPathPoint point1;
  SvgPathPoint point2;
  bool arc_large = false;
  bool arc_sweep = false;
};

using SvgPath = std::vector<SvgPathSegment>;

// Nullopt for path data with an error anywhere. It is empty where `data` is, or
// has spaces alone.
std::optional<SvgPath> ParseSvgPath(std::u16string_view data);
// What comes before the first error, which is all that the d attribute of an
// SVG path keeps of its data.
SvgPath ParseSvgPathUntilError(std::u16string_view data);

// The same path with absolute commands alone.
SvgPath AbsoluteSvgPath(const SvgPath& path);

// The path's data as Blink writes it, such as "M 1 2 L 3 4 Z".
std::u16string SvgPathText(const SvgPath& path);

}  // namespace mitto

#endif  // MITTO_CSS_SVG_PATH_H_
