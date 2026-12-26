// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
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
// Upstream: third_party/blink/renderer/core/layout/shapes/polygon_shape.cc
// Upstream: third_party/blink/renderer/core/layout/shapes/shape_interval.h
// Upstream: third_party/blink/renderer/platform/geometry/float_polygon.cc

#include "mitto/layout/shapes/polygon_shape.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>

#include "base/check_op.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

using Edge = PolygonShape::Edge;

class ShapeInterval {
 public:
  ShapeInterval() = default;
  ShapeInterval(float x1, float x2) : x1_(x1), x2_(x2) { DCHECK_GE(x2, x1); }

  float X1() const { return IsUndefined() ? 0 : x1_; }
  float X2() const { return IsUndefined() ? 0 : x2_; }
  bool IsEmpty() const { return IsUndefined() || x1_ == x2_; }

  void Unite(const ShapeInterval& interval) {
    if (interval.IsUndefined()) {
      return;
    }
    if (IsUndefined()) {
      *this = interval;
      return;
    }
    x1_ = std::min(x1_, interval.x1_);
    x2_ = std::max(x2_, interval.x2_);
  }

 private:
  bool IsUndefined() const { return x2_ < x1_; }

  float x1_ = -1;
  float x2_ = -2;
};

bool AreCollinearPoints(const gfx::PointF& p0,
                        const gfx::PointF& p1,
                        const gfx::PointF& p2) {
  return !gfx::CrossProduct(p1 - p0, p2 - p0);
}

size_t NextVertexIndex(size_t vertex_index, size_t n_vertices, bool clockwise) {
  return ((clockwise) ? vertex_index + 1 : vertex_index - 1 + n_vertices) %
         n_vertices;
}

size_t FindNextEdgeVertexIndex(const std::vector<gfx::PointF>& vertices,
                               size_t vertex_index1,
                               bool clockwise) {
  const size_t n_vertices = vertices.size();
  size_t vertex_index2 = NextVertexIndex(vertex_index1, n_vertices, clockwise);

  while (vertex_index2 && vertices[vertex_index1] == vertices[vertex_index2]) {
    vertex_index2 = NextVertexIndex(vertex_index2, n_vertices, clockwise);
  }

  while (vertex_index2) {
    const size_t vertex_index3 =
        NextVertexIndex(vertex_index2, n_vertices, clockwise);
    if (!AreCollinearPoints(vertices[vertex_index1], vertices[vertex_index2],
                            vertices[vertex_index3])) {
      break;
    }
    vertex_index2 = vertex_index3;
  }

  return vertex_index2;
}

gfx::Vector2dF InwardEdgeNormal(const Edge& edge) {
  const gfx::Vector2dF edge_delta = edge.vertex2 - edge.vertex1;
  if (!edge_delta.x()) {
    return gfx::Vector2dF((edge_delta.y() > 0 ? -1 : 1), 0);
  }
  if (!edge_delta.y()) {
    return gfx::Vector2dF(0, (edge_delta.x() > 0 ? 1 : -1));
  }
  const float edge_length = edge_delta.Length();
  return gfx::Vector2dF(-edge_delta.y() / edge_length,
                        edge_delta.x() / edge_length);
}

Edge OffsetEdge(const Edge& edge, const gfx::Vector2dF& offset) {
  return {.vertex1 = edge.vertex1 + offset, .vertex2 = edge.vertex2 + offset};
}

float XIntercept(const Edge& edge, float y) {
  DCHECK_GE(y, edge.MinY());
  DCHECK_LE(y, edge.MaxY());

  const gfx::PointF& vertex1 = edge.vertex1;
  const gfx::PointF& vertex2 = edge.vertex2;
  if (vertex1.y() == vertex2.y() || vertex1.x() == vertex2.x()) {
    return edge.MinX();
  }
  if (y == edge.MinY()) {
    return vertex1.y() < vertex2.y() ? vertex1.x() : vertex2.x();
  }
  if (y == edge.MaxY()) {
    return vertex1.y() > vertex2.y() ? vertex1.x() : vertex2.x();
  }

  return vertex1.x() + ((y - vertex1.y()) * (vertex2.x() - vertex1.x()) /
                        (vertex2.y() - vertex1.y()));
}

ShapeInterval ClippedEdgeXRange(const Edge& edge, float y1, float y2) {
  const float min_y = edge.MinY();
  const float max_y = edge.MaxY();
  if (y2 < min_y || y1 > max_y || (y1 == max_y && min_y <= y1) ||
      (y2 == min_y && max_y >= y2)) {
    return ShapeInterval();
  }

  if (y1 <= min_y && y2 >= max_y) {
    return ShapeInterval(edge.MinX(), edge.MaxX());
  }

  // Clip the edge line segment to the vertical range y1,y2 and then return
  // the clipped line segment's horizontal range.
  const bool is_downward = edge.vertex1.y() < edge.vertex2.y();
  const gfx::PointF& min_y_vertex = is_downward ? edge.vertex1 : edge.vertex2;
  const gfx::PointF& max_y_vertex = is_downward ? edge.vertex2 : edge.vertex1;
  const float x_for_y1 =
      (min_y_vertex.y() < y1) ? XIntercept(edge, y1) : min_y_vertex.x();
  const float x_for_y2 =
      (max_y_vertex.y() > y2) ? XIntercept(edge, y2) : max_y_vertex.x();
  return ShapeInterval(std::min(x_for_y1, x_for_y2),
                       std::max(x_for_y1, x_for_y2));
}

float CircleXIntercept(float y, float radius) {
  DCHECK_GT(radius, 0);
  return radius * sqrt(1 - (y * y) / (radius * radius));
}

ShapeInterval ClippedCircleXRange(const gfx::PointF& center,
                                  float radius,
                                  float y1,
                                  float y2) {
  if (y1 >= center.y() + radius || y2 <= center.y() - radius) {
    return ShapeInterval();
  }

  if (center.y() >= y1 && center.y() <= y2) {
    return ShapeInterval(center.x() - radius, center.x() + radius);
  }

  // Clip the circle to the vertical range y1,y2 and return the extent of the
  // clipped circle's projection on the X axis

  const float xi =
      CircleXIntercept((y2 < center.y() ? y2 : y1) - center.y(), radius);
  return ShapeInterval(center.x() - xi, center.x() + xi);
}

}  // namespace

float PolygonShape::Edge::MinX() const {
  return std::min(vertex1.x(), vertex2.x());
}

float PolygonShape::Edge::MinY() const {
  return std::min(vertex1.y(), vertex2.y());
}

float PolygonShape::Edge::MaxX() const {
  return std::max(vertex1.x(), vertex2.x());
}

float PolygonShape::Edge::MaxY() const {
  return std::max(vertex1.y(), vertex2.y());
}

PolygonShape::PolygonShape(const std::vector<gfx::PointF>& vertices,
                           float margin)
    : Shape(margin) {
  const size_t n_vertices = vertices.size();
  if (n_vertices) {
    bounding_box_.set_origin(vertices[0]);
  }
  if (n_vertices < 3) {
    return;
  }

  size_t min_vertex_index = 0;
  for (size_t i = 1; i < n_vertices; ++i) {
    const gfx::PointF& vertex = vertices[i];
    const gfx::PointF& min_vertex = vertices[min_vertex_index];
    if (vertex.y() < min_vertex.y() ||
        (vertex.y() == min_vertex.y() && vertex.x() < min_vertex.x())) {
      min_vertex_index = i;
    }
  }
  const gfx::PointF& next_vertex =
      vertices[(min_vertex_index + 1) % n_vertices];
  const gfx::PointF& prev_vertex =
      vertices[(min_vertex_index + n_vertices - 1) % n_vertices];
  const bool clockwise =
      gfx::CrossProduct(vertices[min_vertex_index] - prev_vertex,
                        next_vertex - prev_vertex) > 0;

  size_t vertex_index1 = 0;
  do {
    bounding_box_.UnionEvenIfEmpty(
        gfx::RectF(vertices[vertex_index1], gfx::SizeF()));
    const size_t vertex_index2 =
        FindNextEdgeVertexIndex(vertices, vertex_index1, clockwise);
    edges_.push_back({.vertex1 = vertices[vertex_index1],
                      .vertex2 = vertices[vertex_index2]});
    vertex_index1 = vertex_index2;
  } while (vertex_index1);

  if (edges_.size() > 3) {
    const Edge& last_edge = edges_.back();
    if (AreCollinearPoints(last_edge.vertex1, last_edge.vertex2,
                           edges_.front().vertex2)) {
      edges_.front().vertex1 = last_edge.vertex1;
      edges_.pop_back();
    }
  }

  if (edges_.size() < 3) {
    edges_.clear();
  }
}

PolygonShape::~PolygonShape() = default;

LogicalRect PolygonShape::ShapeMarginLogicalBoundingBox() const {
  gfx::RectF box = bounding_box_;
  box.Outset(ShapeMargin());
  return LogicalRect(LayoutUnit(box.x()), LayoutUnit(box.y()),
                     LayoutUnit(box.width()), LayoutUnit(box.height()));
}

LineSegment PolygonShape::GetExcludedInterval(LayoutUnit logical_top,
                                              LayoutUnit logical_height) const {
  const float y1 = logical_top.ToFloat();
  const float y2 = logical_top.ToFloat() + logical_height.ToFloat();
  const float margin = ShapeMargin();

  if (edges_.empty() || bounding_box_.IsEmpty()) {
    return LineSegment();
  }

  ShapeInterval excluded_interval;
  for (const Edge& edge : edges_) {
    const bool overlaps =
        y2 + margin >= edge.MinY() && y1 - margin <= edge.MaxY();
    if (!overlaps || edge.MaxY() == edge.MinY()) {
      continue;
    }
    if (!margin) {
      excluded_interval.Unite(ClippedEdgeXRange(edge, y1, y2));
      continue;
    }
    const gfx::Vector2dF inward =
        gfx::ScaleVector2d(InwardEdgeNormal(edge), margin);
    excluded_interval.Unite(
        ClippedEdgeXRange(OffsetEdge(edge, -inward), y1, y2));
    excluded_interval.Unite(
        ClippedEdgeXRange(OffsetEdge(edge, inward), y1, y2));
    excluded_interval.Unite(ClippedCircleXRange(edge.vertex1, margin, y1, y2));
    excluded_interval.Unite(ClippedCircleXRange(edge.vertex2, margin, y1, y2));
  }

  if (excluded_interval.IsEmpty()) {
    return LineSegment();
  }

  return LineSegment(excluded_interval.X1(), excluded_interval.X2());
}

}  // namespace mitto
