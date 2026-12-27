// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_layout_attributes_builder.cc

#include "mitto/layout/svg/svg_text_layout_attributes_builder.h"

#include <algorithm>
#include <utility>

#include "base/check_op.h"
#include "base/containers/adapters.h"
#include "base/memory/raw_ref.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_length.h"
#include "mitto/dom/svg_lists.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

// Iterates over x/y/dx/dy/rotate attributes on an SVGTextPositioningElement.
//
// This class is used only by LayoutAttributesStack. Blink reads each value as a
// character asks for it.
class LayoutAttributesIterator final {
 public:
  LayoutAttributesIterator(SVGTextPositioningElement& element,
                           bool in_text_path)
      : x_(element.X()->UserUnits()),
        y_(element.Y()->UserUnits()),
        dx_(element.Dx()->UserUnits()),
        dy_(element.Dy()->UserUnits()),
        rotate_(element.Rotate()->Numbers()),
        in_text_path_(in_text_path) {}

  bool HasX() const { return consumed_ < x_.size(); }
  bool HasY() const { return consumed_ < y_.size(); }

  // The value of the current character in each list, or EmptyValue().
  float X() const { return ValueIn(x_); }
  float Y() const { return ValueIn(y_); }
  float Dx() const { return ValueIn(dx_); }
  float Dy() const { return ValueIn(dy_); }

  float MatchedOrLastRotate() const {
    if (rotate_.empty()) {
      return SvgCharacterData::EmptyValue();
    }
    return consumed_ < rotate_.size() ? rotate_[consumed_] : rotate_.back();
  }

  bool InTextPath() const { return in_text_path_; }

  // This function should be called whenever we handled an addressable
  // character in a descendant LayoutText.
  void Advance() { ++consumed_; }

 private:
  float ValueIn(const std::vector<float>& values) const {
    return consumed_ < values.size() ? values[consumed_]
                                     : SvgCharacterData::EmptyValue();
  }

  std::vector<float> x_;
  std::vector<float> y_;
  std::vector<float> dx_;
  std::vector<float> dy_;
  std::vector<float> rotate_;
  bool in_text_path_;
  // How many addressable characters in this element are consumed.
  size_t consumed_ = 0;
};

// A stack of LayoutAttributesIterator.
class LayoutAttributesStack final {
 public:
  LayoutAttributesStack() = default;
  LayoutAttributesStack(const LayoutAttributesStack&) = delete;
  LayoutAttributesStack& operator=(const LayoutAttributesStack&) = delete;
  ~LayoutAttributesStack() { DCHECK(stack_.empty()); }

  void Push(const LayoutObject& layout_object, bool in_text_path) {
    stack_.emplace_back(
        static_cast<SVGTextPositioningElement&>(*layout_object.GetNode()),
        in_text_path);
  }
  void Pop() { stack_.pop_back(); }

  // Advance all of iterators in the stack.
  void Advance() {
    DCHECK(!stack_.empty());
    for (LayoutAttributesIterator& iterator : stack_) {
      iterator.Advance();
    }
  }

  // Each returns the effective value of the attribute, which is that of the
  // innermost element that has one, or EmptyValue().
  float X() const { return Innermost(&LayoutAttributesIterator::X); }
  float Y() const { return Innermost(&LayoutAttributesIterator::Y); }
  float Dx() const { return Innermost(&LayoutAttributesIterator::Dx); }
  float Dy() const { return Innermost(&LayoutAttributesIterator::Dy); }
  float MatchedOrLastRotate() const {
    return Innermost(&LayoutAttributesIterator::MatchedOrLastRotate);
  }

  bool ShouldStartAnchoredChunk(bool horizontal) const {
    // According to the algorithm, the x/y attributes on the nearest
    // SVGTextPositioningElement should overwrite |anchored chunk| flag set by
    // ancestors.  It's incorrect.
    // https://github.com/w3c/svgwg/issues/839
    //
    // If the current position is not in a <textPath>, we should just check
    // existence of available x/y attributes in ancestors.
    // Otherwise, we should check available x/y attributes declared in the
    // <textPath> descendants.
    if (!stack_.back().InTextPath()) {
      return !SvgCharacterData::IsEmptyValue(X()) ||
             !SvgCharacterData::IsEmptyValue(Y());
    }

    for (const LayoutAttributesIterator& iterator : base::Reversed(stack_)) {
      if (!iterator.InTextPath()) {
        return false;
      }
      if (horizontal ? iterator.HasX() : iterator.HasY()) {
        return true;
      }
    }
    return false;
  }

 private:
  float Innermost(float (LayoutAttributesIterator::*value)() const) const {
    for (const LayoutAttributesIterator& iterator : base::Reversed(stack_)) {
      const float result = (iterator.*value)();
      if (!SvgCharacterData::IsEmptyValue(result)) {
        return result;
      }
    }
    return SvgCharacterData::EmptyValue();
  }

  std::vector<LayoutAttributesIterator> stack_;
};

bool HasUpdated(const SvgCharacterData& data) {
  return data.HasX() || data.HasY() || data.HasDx() || data.HasDy() ||
         data.HasRotate() || data.anchored_chunk;
}

bool HasValidTextLength(const LayoutObject& layout_object) {
  auto* const node = layout_object.GetNode();
  if (!node || !IsSVGElement(node)) {
    return false;
  }
  auto& element = static_cast<SVGElement&>(*node);
  if (!element.IsSVGTextContentElement()) {
    return false;
  }
  auto& text_content = static_cast<SVGTextContentElement&>(element);
  // The length is 0 if the textLength attribute has an invalid string. Legacy
  // SVG <text> skips textLength processing if the attribute is "0" or invalid.
  // Firefox skips textLength processing if textLength value is smaller than the
  // intrinsic width of the text. This code follows the legacy behavior.
  return text_content.TextLengthIsSpecifiedByUser() &&
         text_content.TextLength()->UserUnits() > 0.0f;
}

}  // namespace

SvgTextLayoutAttributesBuilder::SvgTextLayoutAttributesBuilder(
    const LayoutBlockFlow& block_flow)
    : block_flow_(block_flow) {}

SvgTextLayoutAttributesBuilder::~SvgTextLayoutAttributesBuilder() = default;

// This is an implementation of "3. Resolve character positioning" in [1],
// without recursion.
//
// An SvgCharacterData stores resolve_x, resolve_y, resolve_dx, resolve_dy,
// "rotate" of result[], and "anchored chunk" of result[].
//
// [1]: https://svgwg.org/svg2-draft/text.html#TextLayoutAlgorithm
void SvgTextLayoutAttributesBuilder::Build(std::u16string_view ifc_text_content,
                                           const InlineItems& items) {
  LayoutAttributesStack attr_stack;
  // The boxes with a textLength that are open. No end is known yet.
  HeapValueVector<SvgTextContentRange> text_length_stack;
  uint32_t addressable_index = 0;
  bool is_first_char = true;
  bool in_text_path = false;
  uint32_t text_path_start = 0;
  bool first_char_in_text_path = false;
  const bool horizontal = block_flow_.IsHorizontalWritingMode();

  const auto push_text_length = [&](const LayoutObject& object) {
    if (HasValidTextLength(object)) {
      SvgTextContentRange range;
      range.layout_object = &object;
      range.start_index = addressable_index;
      text_length_stack.push_back(range);
    }
  };
  const auto pop_text_length = [&] {
    SvgTextContentRange range = text_length_stack.back();
    text_length_stack.pop_back();
    if (range.start_index != addressable_index) {
      range.end_index = addressable_index - 1;
      text_length_range_list_.push_back(range);
    }
  };

  attr_stack.Push(block_flow_, in_text_path);
  push_text_length(block_flow_);
  for (size_t item_index = 0; item_index < items.size(); ++item_index) {
    const InlineItem& item = *items[item_index];
    const LayoutObject* const object = item.GetLayoutObject();

    if (item.Type() == InlineItem::kOpenTag) {
      if (object->IsSVGTSpan()) {
        attr_stack.Push(*object, in_text_path);
      } else if (object->IsSVGTextPath()) {
        // 2.2. Set the "anchored chunk" flag of result[index] to true.
        first_char_in_text_path = true;
        // 2.3. Set in_text_path flag true.
        in_text_path = true;
        text_path_start = addressable_index;
      }
      push_text_length(*object);
    } else if (item.Type() == InlineItem::kCloseTag) {
      if (object->IsSVGTSpan()) {
        attr_stack.Pop();
      } else if (object->IsSVGTextPath()) {
        // 4.1. Set "in_text_path" flag false.
        // According to the specification, <textPath> can't be nested.
        in_text_path = false;
        first_char_in_text_path = false;
        if (addressable_index != text_path_start) {
          SvgTextContentRange range;
          range.layout_object = object;
          range.start_index = text_path_start;
          range.end_index = addressable_index - 1;
          text_path_range_list_.push_back(range);
        }
      }
      if (!text_length_stack.empty() &&
          text_length_stack.back().layout_object == object) {
        pop_text_length();
      }
    } else if (item.Type() != InlineItem::kText) {
      continue;
    }

    const std::u16string_view item_string =
        ifc_text_content.substr(item.StartOffset(), item.Length());
    for (size_t i = 0; i < item_string.size();) {
      SvgCharacterData data;

      // 2.2. Set the "anchored chunk" flag of result[index] to true.
      // 1.6.1.1. If i < new_check_count, then set the "anchored chunk" flag
      // of result[index + j] to true. Else set the flag to false.
      data.anchored_chunk = first_char_in_text_path ||
                            attr_stack.ShouldStartAnchoredChunk(horizontal);

      // 1.6.1.2. If i < length of x, then set resolve_x[index + j] to x[i].
      data.x = attr_stack.X();

      // 1.6.1.3. If "in_text_path" flag is true and the "horizontal" flag is
      // false, unset resolve_x[index].
      if (in_text_path && !horizontal) {
        data.x = SvgCharacterData::EmptyValue();
      }
      // Not in the specification; Set X of the first character in a
      // <textPath> to 0 in order to:
      //   - Reset dx in AdjustPositionsDxDy().
      //   - Anchor at 0 in ApplyAnchoring().
      // https://github.com/w3c/svgwg/issues/274
      if (first_char_in_text_path && horizontal && !data.HasX()) {
        data.x = 0.0f;
      }

      // 1.6.1.4. If i < length of y, then set resolve_y[index + j] to y[i].
      data.y = attr_stack.Y();

      // 1.6.1.5. If "in_text_path" flag is true and the "horizontal" flag is
      // true, unset resolve_y[index].
      if (in_text_path && horizontal) {
        data.y = SvgCharacterData::EmptyValue();
      }
      // Not in the specification; Set Y of the first character in a
      // <textPath> to 0 in order to:
      //   - Reset dy in AdjustPositionsDxDy().
      //   - Anchor at 0 in ApplyAnchoring().
      // https://github.com/w3c/svgwg/issues/274
      if (first_char_in_text_path && !horizontal && !data.HasY()) {
        data.y = 0.0f;
      }

      first_char_in_text_path = false;

      // Not in the specification; The following code sets the initial inline
      // offset of 'current text position' to 0.
      // See InlineLayoutAlgorithm::CreateLine() for the initial block offset.
      if (is_first_char) {
        is_first_char = false;
        if (horizontal) {
          if (!data.HasX()) {
            data.x = 0.0f;
          }
        } else {
          if (!data.HasY()) {
            data.y = 0.0f;
          }
        }
      }

      // 1.6.1.6. If i < length of dx, then set resolve_dx[index + j] to dx[i].
      data.dx = attr_stack.Dx();

      // 1.6.1.7. If i < length of dy, then set resolve_dy[index + j] to dy[i].
      data.dy = attr_stack.Dy();

      // 1.6.1.8. If i < length of rotate, then set the angle value of
      // result[index + j] to rotate[i]. Otherwise, if rotate is not empty,
      // then set result[index + j] to result[index + j - 1].
      data.rotate = attr_stack.MatchedOrLastRotate();

      if (HasUpdated(data)) {
        resolved_.emplace_back(addressable_index, data);
        ifc_text_content_offsets_.push_back(item.StartOffset() +
                                            static_cast<uint32_t>(i));
      }
      ++addressable_index;
      attr_stack.Advance();
      U16_FWD_1(item_string, i, item_string.size());
    }
  }
  if (!text_length_stack.empty()) {
    DCHECK_EQ(text_length_stack.size(), 1u);
    DCHECK_EQ(text_length_stack.back().layout_object, &block_flow_);
    // Blink adds the range of a <text> without a character too, whose end is
    // then the largest index, and which no character is in either.
    pop_text_length();
  }
  attr_stack.Pop();
  DCHECK_EQ(resolved_.size(), ifc_text_content_offsets_.size());
}

SvgInlineNodeData* SvgTextLayoutAttributesBuilder::CreateSvgInlineNodeData() {
  auto* const svg_node_data =
      bindings::MakeGarbageCollected<SvgInlineNodeData>();
  svg_node_data->character_data_list = std::move(resolved_);
  svg_node_data->text_length_range_list = std::move(text_length_range_list_);
  svg_node_data->text_path_range_list = std::move(text_path_range_list_);
  return svg_node_data;
}

}  // namespace mitto
