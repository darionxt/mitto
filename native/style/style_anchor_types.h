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
// Copyright 2017 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a style says of the anchors that a box is placed by, and the names that
// styles give and refer to, each with the tree of the style sheet that has it.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/style/default_anchor_data.h
// Upstream: third_party/blink/renderer/core/style/position_area.h
// Upstream: third_party/blink/renderer/core/style/position_try_fallbacks.h
// Upstream: third_party/blink/renderer/core/style/scoped_css_name.h
// Upstream: third_party/blink/renderer/core/style/style_name_scope.h
// Upstream: third_party/blink/renderer/core/style/style_position_anchor.h
// Upstream: third_party/blink/renderer/core/style/style_view_transition_name.h

#ifndef MITTO_STYLE_STYLE_ANCHOR_TYPES_H_
#define MITTO_STYLE_STYLE_ANCHOR_TYPES_H_

#include <stdint.h>

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_value_id.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_alignment_data.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

// A name and the tree of the style sheet that has it. A name of another tree is
// another name.
struct ScopedCssName {
  bool operator==(const ScopedCssName&) const = default;

  std::u16string name;
  StyleTreeId tree;
};

// The names that a property gives, such as anchor-name.
class StyleNameList : public base::RefCounted<StyleNameList> {
 public:
  StyleNameList(std::vector<std::u16string> names, StyleTreeId tree);
  StyleNameList(const StyleNameList&) = delete;
  StyleNameList& operator=(const StyleNameList&) = delete;

  bool operator==(const StyleNameList& other) const {
    return names_ == other.names_ && tree_ == other.tree_;
  }

  // One is empty for `none` in a list, which a timeline may have.
  const std::vector<std::u16string>& Names() const { return names_; }
  // Of all of them.
  StyleTreeId Tree() const { return tree_; }

 private:
  friend class base::RefCounted<StyleNameList>;
  ~StyleNameList();

  const std::vector<std::u16string> names_;
  const StyleTreeId tree_;
};

// The names that an element keeps to its subtree: none, all or some, as
// anchor-scope, timeline-scope and trigger-scope say.
class StyleNameScope {
 public:
  enum class Type : uint8_t { kNone, kAll, kNames };

  // kNone.
  StyleNameScope();
  // kAll: every name of `tree`.
  explicit StyleNameScope(StyleTreeId tree);
  // kNames, of `tree`.
  StyleNameScope(std::vector<std::u16string> names, StyleTreeId tree);
  StyleNameScope(const StyleNameScope&);
  StyleNameScope(StyleNameScope&&);
  StyleNameScope& operator=(const StyleNameScope&);
  StyleNameScope& operator=(StyleNameScope&&);
  ~StyleNameScope();

  bool operator==(const StyleNameScope&) const = default;

  Type GetType() const { return type_; }
  const std::vector<std::u16string>& Names() const { return names_; }
  // Of all of them. Null for kNone.
  StyleTreeId Tree() const { return tree_; }
  bool Contains(const ScopedCssName& name) const;

 private:
  Type type_ = Type::kNone;
  std::vector<std::u16string> names_;
  StyleTreeId tree_;
};

// One of a property's keywords, or a name: position-anchor and
// view-transition-group.
class StyleKeywordOrName {
 public:
  explicit StyleKeywordOrName(CssValueId keyword);
  explicit StyleKeywordOrName(ScopedCssName name);
  StyleKeywordOrName(const StyleKeywordOrName&);
  StyleKeywordOrName(StyleKeywordOrName&&);
  StyleKeywordOrName& operator=(const StyleKeywordOrName&);
  StyleKeywordOrName& operator=(StyleKeywordOrName&&);
  ~StyleKeywordOrName();

  bool operator==(const StyleKeywordOrName&) const = default;

  // kInvalid for a name.
  CssValueId Keyword() const { return keyword_; }
  // Empty for a keyword.
  const ScopedCssName& Name() const { return name_; }

 private:
  CssValueId keyword_ = CssValueId::kInvalid;
  ScopedCssName name_;
};

// What view-transition-name gives: a name, or one for each element, as
// `match-element` asks for. `auto` is for a feature that Chrome has off.
class StyleViewTransitionName
    : public base::RefCounted<StyleViewTransitionName> {
 public:
  // `match-element`, which counts in the document's tree, whatever tree its
  // style sheet is of.
  StyleViewTransitionName();
  explicit StyleViewTransitionName(ScopedCssName name);
  StyleViewTransitionName(const StyleViewTransitionName&) = delete;
  StyleViewTransitionName& operator=(const StyleViewTransitionName&) = delete;

  bool operator==(const StyleViewTransitionName& other) const {
    return name_ == other.name_;
  }

  bool IsMatchElement() const { return name_.name.empty(); }
  // Empty for `match-element`.
  const ScopedCssName& Name() const { return name_; }

 private:
  friend class base::RefCounted<StyleViewTransitionName>;
  ~StyleViewTransitionName();

  const ScopedCssName name_;
};

// An end of what position-area picks in one axis. But for the first three and
// the last, each is a side, of the containing block or of the box itself.
enum class PositionAreaRegion : uint8_t {
  kNone,
  kAll,
  kCenter,
  kStart,
  kEnd,
  kSelfStart,
  kSelfEnd,
  kInlineStart,
  kInlineEnd,
  kSelfInlineStart,
  kSelfInlineEnd,
  kBlockStart,
  kBlockEnd,
  kSelfBlockStart,
  kSelfBlockEnd,
  kTop,
  kBottom,
  kLeft,
  kRight,
  kXStart,
  kXEnd,
  kYStart,
  kYEnd,
  kSelfXStart,
  kSelfXEnd,
  kSelfYStart,
  kSelfYEnd,
  // Of a container query alone.
  kAny,
};

// position-area: in each of the two axes, which layout tells apart, the regions
// from one to another. `span-right` goes from the center to the right, and
// `right` from the right to itself.
class PositionArea {
 public:
  struct Span {
    PositionAreaRegion start = PositionAreaRegion::kNone;
    PositionAreaRegion end = PositionAreaRegion::kNone;

    bool operator==(const Span&) const = default;

    // `keyword` is one that position-area takes, or `any`.
    static Span FromKeyword(CssValueId keyword);
    CssValueId ToKeyword() const;
  };

  // none.
  constexpr PositionArea() = default;
  constexpr PositionArea(Span first, Span second)
      : first_(first), second_(second) {}

  bool operator==(const PositionArea&) const = default;

  bool IsNone() const { return first_.start == PositionAreaRegion::kNone; }
  // Whether each span is the same as in `other`, or `any` in one of the two.
  bool Matches(const PositionArea& other) const;
  const Span& First() const { return first_; }
  const Span& Second() const { return second_; }

  // The same with a first span from top to bottom, and a second one from left
  // to right.
  PositionArea ToPhysical(WritingDirectionMode container_writing_direction,
                          WritingDirectionMode self_writing_direction) const;

  // What `normal` is for align-self and for justify-self, so that a box in the
  // area lies at its anchor. The area is a physical one.
  std::pair<StyleSelfAlignmentData, StyleSelfAlignmentData>
  AlignJustifySelfFromPhysical(
      WritingDirectionMode container_writing_direction) const;

 private:
  Span first_;
  Span second_;
};

// How far the containing block that position-area picks is from each side of
// the box's own.
struct PositionAreaOffsets {
  struct Side {
    bool operator==(const Side&) const = default;

    LayoutUnit inset;
    // Whether the area goes out to this side, so that it is as far as the box
    // can scroll.
    bool behaves_as_auto = false;
  };

  bool operator==(const PositionAreaOffsets&) const = default;

  Side top;
  Side right;
  Side bottom;
  Side left;
};

// What tells the default anchor of a box: position-anchor, and for `normal`
// whether there is a position-area.
class DefaultAnchorData {
 public:
  enum class Type : uint8_t {
    kNone,
    // The implicit anchor, such as the element of a pseudo-element.
    kAuto,
    kName,
  };

  DefaultAnchorData(StyleKeywordOrName position_anchor,
                    PositionArea position_area);
  DefaultAnchorData(const DefaultAnchorData&);
  DefaultAnchorData(DefaultAnchorData&&);
  DefaultAnchorData& operator=(const DefaultAnchorData&);
  DefaultAnchorData& operator=(DefaultAnchorData&&);
  ~DefaultAnchorData();

  bool operator==(const DefaultAnchorData&) const = default;

  Type GetType() const;
  // Of kName alone.
  const ScopedCssName& Name() const { return position_anchor_.Name(); }
  const PositionArea& GetPositionArea() const { return position_area_; }

 private:
  StyleKeywordOrName position_anchor_;
  PositionArea position_area_;
};

// One of position-try-fallbacks: an area, or a @position-try rule and what
// flips the style, in the order of the value.
struct PositionTryFallback {
  // Each of flip-block, flip-inline, flip-start, flip-x and flip-y once. Blink
  // has room for three, and ends the process at a fourth.
  using Tactics = std::array<TryTactic, 5>;

  PositionTryFallback();
  PositionTryFallback(const PositionTryFallback&);
  PositionTryFallback(PositionTryFallback&&);
  PositionTryFallback& operator=(const PositionTryFallback&);
  PositionTryFallback& operator=(PositionTryFallback&&);
  ~PositionTryFallback();

  bool operator==(const PositionTryFallback&) const = default;

  // Whether anchored(fallback: ...) in @container finds the one in the other,
  // whatever the tree of each. The areas are physical ones.
  bool Matches(const PositionTryFallback& other) const;

  PositionArea position_area;
  // Empty without a rule.
  ScopedCssName rule_name;
  Tactics tactics = {};
};

class PositionTryFallbacks : public base::RefCounted<PositionTryFallbacks> {
 public:
  explicit PositionTryFallbacks(std::vector<PositionTryFallback> fallbacks);
  PositionTryFallbacks(const PositionTryFallbacks&) = delete;
  PositionTryFallbacks& operator=(const PositionTryFallbacks&) = delete;

  bool operator==(const PositionTryFallbacks& other) const {
    return fallbacks_ == other.fallbacks_;
  }

  const std::vector<PositionTryFallback>& Fallbacks() const {
    return fallbacks_;
  }

 private:
  friend class base::RefCounted<PositionTryFallbacks>;
  ~PositionTryFallbacks();

  const std::vector<PositionTryFallback> fallbacks_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_ANCHOR_TYPES_H_
