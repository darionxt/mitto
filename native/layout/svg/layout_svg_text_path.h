// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text_path.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text_path.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_TEXT_PATH_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_TEXT_PATH_H_

#include <memory>

#include "mitto/geometry/path.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_inline.h"

namespace mitto {

class ComputedStyle;
class SVGTextPathElement;

// This class maps a 1D location in the "path space"; [0, path length] to a
// (2D) point on the path and provides the normal (angle from the x-axis) for
// said point.
class PathPositionMapper {
 public:
  PathPositionMapper(const Path& path,
                     float computed_path_length,
                     float start_offset);
  PathPositionMapper(const PathPositionMapper&) = delete;
  PathPositionMapper& operator=(const PathPositionMapper&) = delete;
  ~PathPositionMapper();

  enum PositionType {
    kOnPath,
    kBeforePath,
    kAfterPath,
  };
  PositionType PointAndNormalAtLength(float length,
                                      PointAndTangent& point_and_tangent);
  float length() const { return path_length_; }
  float StartOffset() const { return path_start_offset_; }

 private:
  Path::PositionCalculator position_calculator_;
  const float path_length_;
  const float path_start_offset_;
};

class LayoutSVGTextPath final : public LayoutSVGInline {
 public:
  explicit LayoutSVGTextPath(SVGTextPathElement* element);

  // The path that its texts are on, or null for none.
  std::unique_ptr<PathPositionMapper> LayoutPath() const;

  // LayoutObject:
  const char* GetName() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
};

template <>
struct DowncastTraits<LayoutSVGTextPath> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGTextPath();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_TEXT_PATH_H_
