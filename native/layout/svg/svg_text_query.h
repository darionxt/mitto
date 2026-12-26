// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What SVGTextContentElement asks of where the characters of a <text>, or of an
// inline box in one, are laid out.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_query.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_query.cc

#ifndef MITTO_LAYOUT_SVG_SVG_TEXT_QUERY_H_
#define MITTO_LAYOUT_SVG_SVG_TEXT_QUERY_H_

#include <stdint.h>

#include "v8/include/cppgc/macros.h"

namespace gfx {
class PointF;
class RectF;
}  // namespace gfx

namespace mitto {

class LayoutObject;

// A character is a UTF-16 code unit of the text that is laid out, in the order
// in which it is read. Of a surrogate pair, each half is as the whole. Lengths
// and places are in user units, and an index is less than
// NumberOfCharacters().
class SvgTextQuery {
  CPPGC_STACK_ALLOCATED();

 public:
  // Of a LayoutSVGText, or a box in one.
  explicit SvgTextQuery(const LayoutObject& query_root)
      : query_root_(query_root) {}

  uint32_t NumberOfCharacters() const;
  float SubStringLength(uint32_t start_index, uint32_t length) const;
  gfx::PointF StartPositionOfCharacter(uint32_t index) const;
  gfx::PointF EndPositionOfCharacter(uint32_t index) const;
  gfx::RectF ExtentOfCharacter(uint32_t index) const;
  float RotationOfCharacter(uint32_t index) const;
  // Returns -1 if no character is there.
  int CharacterNumberAtPosition(const gfx::PointF& position) const;

 private:
  const LayoutObject& query_root_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_TEXT_QUERY_H_
