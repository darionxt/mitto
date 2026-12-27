// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_layout_algorithm.cc

#include "mitto/layout/svg/svg_text_layout_algorithm.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>

#include "base/check_op.h"
#include "base/containers/adapters.h"
#include "base/containers/span.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_length.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/path.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/svg/layout_svg_text_path.h"
#include "mitto/layout/svg/resolved_text_layout_attributes_iterator.h"
#include "mitto/layout/svg/svg_character_data.h"
#include "mitto/layout/svg/svg_inline_node_data.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

const fonts::FontMetrics& MetricsOf(const FragmentItem& item) {
  return item.ScaledFont().GetFont().PrimaryFont().metrics();
}

}  // namespace

// See https://svgwg.org/svg2-draft/text.html#TextLayoutAlgorithm

SvgTextLayoutAlgorithm::SvgTextLayoutAlgorithm(InlineNode node,
                                               WritingMode writing_mode)
    : inline_node_(node),
      inline_direction_(
          WritingDirectionMode(writing_mode, TextDirection::kLtr).InlineEnd()) {
  DCHECK(node.IsSvgText());
}

SvgTextLayoutAlgorithm::~SvgTextLayoutAlgorithm() = default;

PhysicalSize SvgTextLayoutAlgorithm::Layout(const FragmentItemsBuilder& builder,
                                            ItemWithOffsetList& items) {
  // https://svgwg.org/svg2-draft/text.html#TextLayoutAlgorithm
  //
  // The major difference from the algorithm in the specification:
  // We handle only addressable characters. The size of "result",
  // "CSS_positions", and "resolved" is the number of addressable characters.

  // 1. Setup
  // 2. Set flags and assign initial positions
  SetFlags(builder, items);
  if (result_.empty()) {
    return PhysicalSize();
  }

  // 3. Resolve character positioning
  // This was already done when the items were collected. See
  // SvgTextLayoutAttributesBuilder.
  // Copy |rotate| and |anchored_chunk| fields.
  ResolvedTextLayoutAttributesIterator iterator(
      inline_node_.SvgNodeData().character_data_list);
  for (uint32_t i = 0; i < result_.size(); ++i) {
    const SvgCharacterData& resolve = iterator.AdvanceTo(i);
    if (resolve.HasRotate()) {
      result_[i].rotate = resolve.rotate;
    }
    if (resolve.anchored_chunk) {
      result_[i].anchored_chunk = true;
    }
  }

  // 4. Adjust positions: dx, dy
  AdjustPositionsDxDy(items);

  // 5. Apply 'textLength' attribute
  ApplyTextLengthAttribute(items);

  // 6. Adjust positions: x, y
  AdjustPositionsXY(items);

  // 7. Apply anchoring
  ApplyAnchoring(items);

  // 8. Position on path
  PositionOnPath(items);

  return WriteBackToFragmentItems(items);
}

// This function makes |result_| and |css_positions_|.
void SvgTextLayoutAlgorithm::SetFlags(const FragmentItemsBuilder& builder,
                                      const ItemWithOffsetList& items) {
  // This function collects information per an "addressable" character in DOM
  // order. So we need to access FragmentItems in the logical order.
  std::vector<uint32_t> sorted_item_indexes;
  sorted_item_indexes.reserve(items.size());
  for (uint32_t i = 0; i < items.size(); ++i) {
    if (items[i]->Type() == FragmentItem::kText) {
      sorted_item_indexes.push_back(i);
    }
  }
  if (inline_node_.IsBidiEnabled()) {
    std::ranges::sort(sorted_item_indexes, [&](uint32_t a, uint32_t b) {
      return items[a]->StartOffset() < items[b]->StartOffset();
    });
  }

  for (const uint32_t i : sorted_item_indexes) {
    const FragmentItem& item = *items[i];
    // Zero-length item is not addressable.
    if (item.TextLength() == 0) {
      continue;
    }
    SvgPerCharacterInfo info;
    info.item_index = i;
    // 2.3. If the character at index i corresponds to a typographic
    // character at the beginning of a line, then set the "anchored chunk"
    // flag of result[i] to true.
    info.anchored_chunk = result_.empty();
    // 2.4. If addressable is true and middle is false then set
    // CSS_positions[i] to the position of the corresponding typographic
    // character as determined by the CSS renderer.
    const LogicalOffset logical_offset = items[i].offset;
    const LayoutUnit block_offset =
        logical_offset.block_offset +
        MetricsOf(item).FixedAscent(item.Style().GetFontBaseline());
    gfx::PointF offset;
    if (IsHorizontal()) {
      offset.SetPoint(logical_offset.inline_offset.ToFloat(),
                      block_offset.ToFloat());
    } else if (IsVerticalDownward()) {
      offset.SetPoint((-block_offset).ToFloat(),
                      logical_offset.inline_offset.ToFloat());
    } else {
      offset.SetPoint(block_offset.ToFloat(),
                      (-logical_offset.inline_offset).ToFloat());
    }
    css_positions_.push_back(offset);

    info.inline_size =
        (IsHorizontal() ? item.Size().width : item.Size().height).ToFloat();
    result_.push_back(info);

    // 2.2. Set middle to true if the character at index i is the second or
    // later character that corresponds to a typographic character.
    const std::u16string_view text =
        std::u16string_view(builder.TextContent(item.UsesFirstLineStyle()))
            .substr(item.StartOffset(), item.TextLength());
    size_t next = 0;
    U16_FWD_1(text, next, text.size());  // Skip the first code point.
    while (next < text.size()) {
      SvgPerCharacterInfo middle_info;
      middle_info.middle = true;
      middle_info.item_index = i;
      result_.push_back(middle_info);
      css_positions_.push_back(offset);
      U16_FWD_1(text, next, text.size());
    }
  }
}

float SvgTextLayoutAlgorithm::InlinePositionOf(
    const SvgPerCharacterInfo& info) const {
  if (IsHorizontal()) {
    return info.x;
  }
  return IsVerticalDownward() ? info.y : -info.y;
}

void SvgTextLayoutAlgorithm::MoveInInlineDirection(SvgPerCharacterInfo& info,
                                                   float shift) const {
  if (IsHorizontal()) {
    info.x += shift;
  } else if (IsVerticalDownward()) {
    info.y += shift;
  } else {
    info.y -= shift;
  }
}

void SvgTextLayoutAlgorithm::AdjustPositionsDxDy(
    const ItemWithOffsetList& items) {
  // 1. Let shift be the cumulative x and y shifts due to 'x' and 'y'
  // attributes, initialized to (0,0).
  gfx::PointF shift;
  // 2. For each array element with index i in result:
  ResolvedTextLayoutAttributesIterator iterator(
      inline_node_.SvgNodeData().character_data_list);
  for (uint32_t i = 0; i < result_.size(); ++i) {
    const SvgCharacterData& resolve = iterator.AdvanceTo(i);
    // https://github.com/w3c/svgwg/issues/846
    if (resolve.HasX()) {
      shift.set_x(0);
    }
    if (resolve.HasY()) {
      shift.set_y(0);
    }

    // If this character is the first one in a <textPath>, reset both of x
    // and y.
    if (IsFirstCharacterInTextPath(i)) {
      shift = gfx::PointF();
    }

    // 2.1. If resolve_x[i] is unspecified, set it to 0. If resolve_y[i] is
    // unspecified, set it to 0.
    // https://github.com/w3c/svgwg/issues/271
    // 2.2. Let shift.x = shift.x + resolve_x[i] and
    // shift.y = shift.y + resolve_y[i].
    // https://github.com/w3c/svgwg/issues/271
    shift.Offset(resolve.HasDx() ? resolve.dx : 0,
                 resolve.HasDy() ? resolve.dy : 0);
    // 2.3. Let result[i].x = CSS_positions[i].x + shift.x and
    // result[i].y = CSS_positions[i].y + shift.y.
    const float scaling_factor = ScalingFactorAt(items, i);
    result_[i].x =
        ClampToFloat(css_positions_[i].x() + shift.x() * scaling_factor);
    result_[i].y =
        ClampToFloat(css_positions_[i].y() + shift.y() * scaling_factor);
  }
}

void SvgTextLayoutAlgorithm::ApplyTextLengthAttribute(
    const ItemWithOffsetList& items) {
  // Start indexes of the highest textLength elements which were already
  // handled by ResolveTextLength().
  std::vector<uint32_t> resolved_descendant_node_starts;
  for (const SvgTextContentRange& range :
       inline_node_.SvgNodeData().text_length_range_list) {
    ResolveTextLength(items, range, resolved_descendant_node_starts);
  }
}

// The implementation of step 2 of "Procedure: resolve text length"
// in "5. Apply 'textLength' attribute".
//
// This function is called for elements with textLength in the order of
// closed tags. e.g.
//     <text textLength="...">
//       <tspan textLength="...">...</tspan>
//       <tspan textLength="...">...</tspan>
//     </text>
//    1. Called for the first <tspan>.
//    2. Called for the second <tspan>.
//    3. Called for the <text>.
void SvgTextLayoutAlgorithm::ResolveTextLength(
    const ItemWithOffsetList& items,
    const SvgTextContentRange& range,
    std::vector<uint32_t>& resolved_descendant_node_starts) {
  const uint32_t i = range.start_index;
  const uint32_t j_plus_1 = range.end_index + 1;
  auto& element =
      static_cast<SVGTextContentElement&>(*range.layout_object->GetNode());
  const float text_length = ClampToFloat(element.TextLength()->UserUnits() *
                                         ScalingFactorAt(items, i));

  // 2.1. Let a = +Infinity and b = -Infinity.
  float min_position = std::numeric_limits<float>::infinity();
  float max_position = -std::numeric_limits<float>::infinity();

  // 2.2. Let i and j be the global index of the first character and last
  // characters in node, respectively.
  // ==> They are computed in SvgTextLayoutAttributesBuilder.

  // 2.3. For each index k in the range [i, j] where the "addressable" flag of
  // result[k] is true:
  const base::span<SvgPerCharacterInfo> characters =
      base::span(result_).subspan(i, j_plus_1 - i);
  for (const SvgPerCharacterInfo& info : characters) {
    // 2.3.1. If the character at k is a linefeed or carriage return, return. No
    // adjustments due to 'textLength' are made to a node with a forced line
    // break.
    // ==> Blink does not do so.

    // 2.3.2. Let pos = the x coordinate of the position in result[k], if the
    // "horizontal" flag is true, and the y coordinate otherwise.
    const float min_char_pos = InlinePositionOf(info);
    // 2.3.3. Let advance = the advance of the typographic character
    // corresponding to character k.
    // 2.3.4. Set a = min(a, pos, pos + advance).
    min_position = std::min(min_position, min_char_pos);
    // 2.3.5. Set b = max(b, pos, pos + advance).
    max_position = std::max(max_position, min_char_pos + info.inline_size);
  }
  // 2.4. If a != +Infinity then:
  if (min_position == std::numeric_limits<float>::infinity()) {
    return;
  }
  // 2.4.1. Find the distance delta = 'textLength' computed value - (b - a).
  const float delta = text_length - (max_position - min_position);

  float shift;
  if (element.AdjustsLengthOfGlyphs()) {
    // If the target range contains no glyphs, we do nothing.
    if (min_position >= max_position) {
      return;
    }
    const float length_adjust_scale =
        text_length / (max_position - min_position);
    for (SvgPerCharacterInfo& info : characters) {
      const float original_x = info.x;
      const float original_y = info.y;
      if (IsHorizontal()) {
        info.x = min_position + (info.x - min_position) * length_adjust_scale;
      } else if (IsVerticalDownward()) {
        info.y = min_position + (info.y - min_position) * length_adjust_scale;
      } else {
        info.y = -min_position + (info.y + min_position) * length_adjust_scale;
      }
      info.text_length_shift_x += info.x - original_x;
      info.text_length_shift_y += info.y - original_y;
      if (!info.middle && !info.text_length_resolved) {
        info.length_adjust_scale = length_adjust_scale;
        info.inline_size *= length_adjust_scale;
      }
      info.text_length_resolved = true;
    }
    shift = delta;
  } else {
    // 2.4.2. Find n, the total number of typographic characters in this node
    // including any descendant nodes that are not resolved descendant nodes or
    // within a resolved descendant node.
    auto n =
        std::ranges::count_if(characters, [](const SvgPerCharacterInfo& info) {
          return !info.middle && !info.text_length_resolved;
        });
    // 2.4.3. Let n = n + number of resolved descendant nodes - 1.
    n += std::ranges::count_if(resolved_descendant_node_starts,
                               [i, j_plus_1](uint32_t start_index) {
                                 return i <= start_index &&
                                        start_index < j_plus_1;
                               }) -
         1;
    // 2.4.4. Find the per-character adjustment small-delta = delta/n.
    // character_delta should be 0 if n==0 because it means we have no
    // adjustable characters for this textLength.
    const float character_delta = n != 0 ? delta / n : 0;
    // 2.4.5. Let shift = 0.
    shift = 0;
    // 2.4.6. For each index k in the range [i,j]:
    //  ==> This loop should run in visual order.
    std::vector<uint32_t> visual_indexes;
    visual_indexes.reserve(j_plus_1 - i);
    for (uint32_t k = i; k < j_plus_1; ++k) {
      visual_indexes.push_back(k);
    }
    if (inline_node_.IsBidiEnabled()) {
      std::ranges::sort(visual_indexes, [&](uint32_t a, uint32_t b) {
        return result_[a].item_index < result_[b].item_index;
      });
    }

    for (const uint32_t k : visual_indexes) {
      SvgPerCharacterInfo& info = result_[k];
      // 2.4.6.1. Add shift to the x coordinate of the position in result[k], if
      // the "horizontal" flag is true, and to the y coordinate otherwise.
      MoveInInlineDirection(info, shift);
      if (IsHorizontal()) {
        info.text_length_shift_x += shift;
      } else if (IsVerticalDownward()) {
        info.text_length_shift_y += shift;
      } else {
        info.text_length_shift_y -= shift;
      }
      // 2.4.6.2. If the "middle" flag for result[k] is not true and k is not a
      // character in a resolved descendant node other than the first character
      // then shift = shift + small-delta.
      if (!info.middle &&
          (std::ranges::contains(resolved_descendant_node_starts, k) ||
           !info.text_length_resolved)) {
        shift += character_delta;
      }
      info.text_length_resolved = true;
    }
  }
  // We should shift characters until the end of this text chunk.
  // Note: This is not defined by the algorithm. But it seems major SVG
  // engines work so.
  for (size_t k = j_plus_1; k < result_.size() && !result_[k].anchored_chunk;
       ++k) {
    MoveInInlineDirection(result_[k], shift);
  }

  // Remove resolved_descendant_node_starts entries for descendant nodes,
  // and register an entry for this node.
  std::erase_if(resolved_descendant_node_starts,
                [i, j_plus_1](uint32_t start_index) {
                  return i <= start_index && start_index < j_plus_1;
                });
  resolved_descendant_node_starts.push_back(i);
}

void SvgTextLayoutAlgorithm::AdjustPositionsXY(
    const ItemWithOffsetList& items) {
  // This function moves characters to
  //   <position specified by x/y attributes>
  //   + <shift specified by dx/dy attributes>
  //   + <baseline-shift done in the inline layout>
  // css_positions_[i].y() for horizontal text or css_positions_[i].x() for
  // vertical text represents baseline-shift because the block offsets of the
  // normal baseline is 0.

  // 1. Let shift be the current adjustment due to the 'x' and 'y' attributes,
  // initialized to (0,0).
  gfx::PointF shift;
  // 2. Set index = 1.
  // 3. While index < count:
  // 3.5. Set index to index + 1.
  ResolvedTextLayoutAttributesIterator iterator(
      inline_node_.SvgNodeData().character_data_list);
  for (uint32_t i = 0; i < result_.size(); ++i) {
    SvgPerCharacterInfo& info = result_[i];
    const gfx::PointF& css_position = css_positions_[i];
    const float scaling_factor = ScalingFactorAt(items, i);
    const SvgCharacterData& resolve = iterator.AdvanceTo(i);
    // 3.1. If resolved_x[index] is set, then let
    // shift.x = resolved_x[index] - result.x[index].
    // https://github.com/w3c/svgwg/issues/845
    if (resolve.HasX()) {
      shift.set_x(resolve.x * scaling_factor - css_position.x() -
                  info.text_length_shift_x);
      // Take into account of baseline-shift.
      if (!IsHorizontal()) {
        shift.set_x(shift.x() + css_position.x());
      }
      shift.set_x(ClampToFloat(shift.x()));
    }
    // 3.2. If resolved_y[index] is set, then let
    // shift.y = resolved_y[index] - result.y[index].
    // https://github.com/w3c/svgwg/issues/845
    if (resolve.HasY()) {
      shift.set_y(resolve.y * scaling_factor - css_position.y() -
                  info.text_length_shift_y);
      // Take into account of baseline-shift.
      if (IsHorizontal()) {
        shift.set_y(shift.y() + css_position.y());
      }
      shift.set_y(ClampToFloat(shift.y()));
    }

    // If this character is the first one in a <textPath>, reset the
    // block-direction shift.
    if (IsFirstCharacterInTextPath(i)) {
      if (IsHorizontal()) {
        shift.set_y(0);
      } else {
        shift.set_x(0);
      }
    }

    // 3.3. Let result.x[index] = result.x[index] + shift.x and
    // result.y[index] = result.y[index] + shift.y.
    info.x += shift.x();
    info.y += shift.y();
    // 3.4. If the "middle" and "anchored chunk" flags of result[index] are
    // both true, then:
    if (info.middle && info.anchored_chunk) {
      // 3.4.1. Set the "anchored chunk" flag of result[index] to false.
      info.anchored_chunk = false;
      // 3.4.2. If index + 1 < count, then set the "anchored chunk" flag of
      // result[index + 1] to true.
      if (i + 1 < result_.size()) {
        result_[i + 1].anchored_chunk = true;
      }
    }
  }
}

void SvgTextLayoutAlgorithm::ApplyAnchoring(const ItemWithOffsetList& items) {
  DCHECK(!result_.empty());
  DCHECK(result_[0].anchored_chunk);
  // 1. For each slice result[i..j] (inclusive of both i and j), where:
  //  * the "anchored chunk" flag of result[i] is true,
  //  * the "anchored chunk" flags of result[k] where i < k <= j are false, and
  //  * j = count - 1 or the "anchored chunk" flag of result[j + 1] is true;
  base::span<SvgPerCharacterInfo> rest(result_);
  while (!rest.empty()) {
    const auto next_anchor = std::ranges::find_if(
        rest.subspan(1u), [](const auto& info) { return info.anchored_chunk; });
    size_t chunk_size =
        static_cast<size_t>(next_anchor - rest.subspan(1u).begin()) + 1;
    const size_t i = result_.size() - rest.size();
    for (const SvgTextContentRange& range :
         inline_node_.SvgNodeData().text_path_range_list) {
      if (range.start_index <= i && i <= range.end_index) {
        // Anchoring should be scoped within the <textPath>.
        // Non-anchored text following <textPath> will be handled in
        // PositionOnPath().
        chunk_size = std::min(chunk_size, range.end_index - i + 1);
        break;
      }
    }
    const base::span<SvgPerCharacterInfo> chunk = rest.first(chunk_size);
    rest = rest.subspan(chunk_size);

    // 1.1. Let a = +Infinity and b = -Infinity.
    // ==> 'a' is left/top of characters. 'b' is right/top of characters.
    float min_position = std::numeric_limits<float>::infinity();
    float max_position = -std::numeric_limits<float>::infinity();
    // 1.2. For each index k in the range [i, j] where the "addressable" flag
    // of result[k] is true:
    for (const SvgPerCharacterInfo& info : chunk) {
      // The code in this block is simpler than the specification because
      // min_char_pos is always smaller edge of the character though
      // result[k].x/y in the specification is not.

      // 1.2.1. Let pos = the x coordinate of the position in result[k], if
      // the "horizontal" flag is true, and the y coordinate otherwise.
      const float min_char_pos = InlinePositionOf(info);
      // 2.2.2. Let advance = the advance of the typographic character
      // corresponding to character k.
      // 2.2.3. Set a = min(a, pos, pos + advance).
      min_position = std::min(min_position, min_char_pos);
      // 2.2.4. Set b = max(b, pos, pos + advance).
      max_position = std::max(max_position, min_char_pos + info.inline_size);
    }

    // 1.3. if a != +Infinity, then:
    if (min_position == std::numeric_limits<float>::infinity()) {
      continue;
    }
    // 1.3.1. Let shift be the x coordinate of result[i], if the "horizontal"
    // flag is true, and the y coordinate otherwise.
    float shift = InlinePositionOf(chunk.front());

    // 1.3.2. Adjust shift based on the value of text-anchor and direction
    // of the element the character at index i is in:
    //  -> (start, ltr) or (end, rtl)
    //       Set shift = shift - a.
    //  -> (start, rtl) or (end, ltr)
    //       Set shift = shift - b.
    //  -> (middle, ltr) or (middle, rtl)
    //       Set shift = shift - (a + b) / 2.
    const ComputedStyle& style = items[chunk.front().item_index]->Style();
    const bool is_ltr = IsLtr(style.Direction());
    switch (style.TextAnchor()) {
      case ETextAnchor::kStart:
        shift -= is_ltr ? min_position : max_position;
        break;
      case ETextAnchor::kEnd:
        shift -= is_ltr ? max_position : min_position;
        break;
      case ETextAnchor::kMiddle:
        shift -= (min_position + max_position) / 2;
        break;
    }

    // 1.3.3. For each index k in the range [i, j]:
    for (SvgPerCharacterInfo& info : chunk) {
      // 1.3.3.1. Add shift to the x coordinate of the position in result[k],
      // if the "horizontal" flag is true, and to the y coordinate otherwise.
      MoveInInlineDirection(info, shift);
    }
  }
}

void SvgTextLayoutAlgorithm::PositionOnPath(const ItemWithOffsetList& items) {
  const HeapValueVector<SvgTextContentRange>& ranges =
      inline_node_.SvgNodeData().text_path_range_list;
  if (ranges.empty()) {
    return;
  }

  size_t range_index = 0;
  std::optional<size_t> in_path_index;
  std::unique_ptr<PathPositionMapper> path_mapper;

  // 2. Set the "in path" flag to false.
  bool in_path = false;
  // 3. Set the "after path" flag to false.
  bool after_path = false;
  // 4. Let path_end be an offset for characters that follow a 'textPath'
  // element. Set path_end to (0,0).
  gfx::PointF path_end;
  // 1. Set index = 0.
  // 5. While index < count:
  // 5.3. Set index = index + 1.
  for (uint32_t index = 0; index < result_.size(); ++index) {
    SvgPerCharacterInfo& info = result_[index];
    // 5.1. If the character at index i is within a 'textPath' element and
    // corresponds to a typographic character, then:
    if (range_index < ranges.size() &&
        index >= ranges[range_index].start_index &&
        index <= ranges[range_index].end_index) {
      if (!in_path || in_path_index != range_index) {
        path_mapper = To<LayoutSVGTextPath>(*ranges[range_index].layout_object)
                          .LayoutPath();
      }
      // 5.1.1. Set "in path" flag to true.
      in_path = true;
      in_path_index = range_index;
      info.in_text_path = true;
      if (info.middle) {
        // 5.1.3. Otherwise, the "middle" flag of result[index] is true:
        // 5.1.3.1. Set the position and angle values of result[index] to those
        // in result[index - 1].
        info.x = result_[index - 1].x;
        info.y = result_[index - 1].y;
        info.rotate = result_[index - 1].rotate;
      } else {
        // 5.1.2. If the "middle" flag of result[index] is false, then:
        PositionCharacterOnPath(ScalingFactorAt(items, index),
                                path_mapper.get(), info);
      }
    } else {
      // 5.2. If the character at index i is not within a 'textPath' element
      // and corresponds to a typographic character, then:
      // 5.2.1. If the "in path" flag is true:
      if (in_path) {
        // 5.2.1.1. Set the "in path" flag to false.
        in_path = false;
        // 5.2.1.2. Set the "after path" flag to true.
        after_path = true;
        // 5.2.1.3. Set path_end equal to the end point of the path referenced
        // by 'textPath' - the position of result[index].
        if (path_mapper) {
          const float scaling_factor = ScalingFactorAt(items, index);
          PointAndTangent point_tangent;
          path_mapper->PointAndNormalAtLength(path_mapper->length(),
                                              point_tangent);
          path_end.SetPoint(
              ClampToFloat(point_tangent.point.x() * scaling_factor - info.x),
              ClampToFloat(point_tangent.point.y() * scaling_factor - info.y));
        } else {
          // The 'current text position' should be at the next to the last
          // drawn character. Blink looks for it from this one on, not before.
          path_end = gfx::PointF();
          for (const SvgPerCharacterInfo& last :
               base::Reversed(base::span(result_).subspan(index))) {
            if (!last.hidden && !last.middle) {
              SvgPerCharacterInfo next = last;
              MoveInInlineDirection(next, last.inline_size);
              path_end.SetPoint(next.x, next.y);
              break;
            }
          }
          path_end.Offset(-info.x, -info.y);
        }
      }
      // 5.2.2. If the "after path" is true.
      if (after_path) {
        // 5.2.2.1. If anchored chunk of result[index] is true, set the
        // "after path" flag to false.
        if (info.anchored_chunk) {
          after_path = false;
        } else {
          // 5.2.2.2. Else, let result.x[index] = result.x[index] + path_end.x
          // and result.y[index] = result.y[index] + path_end.y.
          info.x += path_end.x();
          info.y += path_end.y();
        }
      }
    }
    if (range_index < ranges.size() && index == ranges[range_index].end_index) {
      ++range_index;
    }
  }
}

void SvgTextLayoutAlgorithm::PositionCharacterOnPath(
    float scaling_factor,
    PathPositionMapper* path_mapper,
    SvgPerCharacterInfo& info) const {
  // 5.1.2.1. Let path be the equivalent path of the basic shape element
  // referenced by the 'textPath' element, or an empty path if the
  // reference is invalid.
  if (!path_mapper) {
    info.hidden = true;
    return;
  }

  // 5.1.2.4. Let offset be the value of the 'textPath' element's
  // 'startOffset' attribute, adjusted due to any 'pathLength'
  // attribute on the referenced element.
  const float offset = path_mapper->StartOffset();

  // 5.1.2.5. Let advance = the advance of the typographic character
  // corresponding to character k.
  // 5.1.2.6. Let (x, y) and angle be the position and angle in
  // result[index].
  // 5.1.2.7. Let mid be a coordinate value depending on the value of
  // the "horizontal" flag:
  //   -> true
  //      mid is x + advance / 2 + offset
  //   -> false
  //      mid is y + advance / 2 + offset
  const float mid =
      (InlinePositionOf(info) + info.inline_size / 2) / scaling_factor + offset;

  // 5.1.2.3. Let length be the length of path.
  // 5.1.2.9. If path is a closed subpath depending on the values of
  // text-anchor and direction of the element the character at index is
  // in:
  //   -> (start, ltr) or (end, rtl)
  //      If mid-offset < 0 or mid-offset > length, set the "hidden"
  //      flag of result[index] to true.
  //   -> (middle, ltr) or (middle, rtl)
  //      If mid-offset < -length/2 or mid-offset > length/2, set the
  //      "hidden" flag of result[index] to true.
  //   -> (start, rtl) or (end, ltr)
  //      If mid-offset < -length or mid-offset > 0, set the "hidden"
  //      flag of result[index] to true.
  //
  // ==> Major browsers don't support the special handling for closed
  //     paths.

  // 5.1.2.10. If the hidden flag is false:
  PointAndTangent point_tangent;
  if (path_mapper->PointAndNormalAtLength(mid, point_tangent) !=
      PathPositionMapper::kOnPath) {
    info.hidden = true;
  }
  info.rotate += point_tangent.tangent_in_degrees;
  if (IsVerticalDownward()) {
    info.rotate -= 90;
  } else if (!IsHorizontal()) {
    info.rotate += 90;
  }
  const float point_x = point_tangent.point.x() * scaling_factor;
  const float point_y = point_tangent.point.y() * scaling_factor;
  if (info.rotate == 0) {
    if (IsHorizontal()) {
      info.x = point_x - info.inline_size / 2;
      info.y = point_y + info.y;
    } else if (IsVerticalDownward()) {
      info.x = point_x + info.x;
      info.y = point_y - info.inline_size / 2;
    } else {
      info.x = point_x + info.x;
      info.y = point_y + info.inline_size / 2;
    }
  } else {
    // Unlike the specification, we just set result[index].x/y to the
    // point along the path. The character is moved by an
    // AffineTransform produced from baseline_shift and inline_size/2.
    // See |FragmentItem::BuildSvgTransformForTextPath()|.
    if (IsHorizontal()) {
      info.baseline_shift = info.y;
    } else {
      info.baseline_shift = IsVerticalDownward() ? info.x : -info.x;
    }
    info.x = point_x;
    info.y = point_y;
  }
  info.x = ClampToFloat(info.x);
  info.y = ClampToFloat(info.y);
}

PhysicalSize SvgTextLayoutAlgorithm::WriteBackToFragmentItems(
    ItemWithOffsetList& items) const {
  gfx::RectF unscaled_visual_rect;
  for (const SvgPerCharacterInfo& info : result_) {
    if (info.middle) {
      continue;
    }
    FragmentItem& item = items[info.item_index].item;
    const fonts::FontMetrics& metrics = MetricsOf(item);
    const FontBaseline font_baseline = item.Style().GetFontBaseline();
    const float ascent = metrics.FixedAscent(font_baseline).ToFloat();
    float x = info.x;
    float y = info.y;
    float width = info.inline_size;
    float height = info.inline_size;
    if (IsHorizontal()) {
      y -= ascent;
      height = item.Size().height.ToFloat();
    } else {
      width = item.Size().width.ToFloat();
      if (IsVerticalDownward()) {
        x -= metrics.FixedDescent(font_baseline).ToFloat();
      } else {
        x -= ascent;
        y -= info.inline_size;
      }
    }
    // Clamp values in order to avoid infinity values.
    const gfx::RectF scaled_rect(ClampToFloat(x), ClampToFloat(y),
                                 ClampToFloat(width), ClampToFloat(height));
    const float scaling_factor = item.SvgScalingFactor();
    auto* const data = bindings::MakeGarbageCollected<SvgFragmentData>();
    data->rect = scaled_rect;
    data->length_adjust_scale = info.length_adjust_scale;
    data->angle = info.rotate;
    data->baseline_shift = info.baseline_shift;
    data->in_text_path = info.in_text_path;
    item.SetSvgFragmentData(data,
                            PhysicalRect::EnclosingRect(gfx::ScaleRect(
                                scaled_rect, 1 / scaling_factor)),
                            info.hidden);

    gfx::RectF transformed_rect =
        item.BuildSvgTransformForBoundingBox().MapRect(scaled_rect);
    transformed_rect.Scale(1 / scaling_factor);
    unscaled_visual_rect.Union(transformed_rect);
  }
  if (items[0]->Type() == FragmentItem::kLine) {
    items[0].item.SetSvgLineLocalRect(
        PhysicalRect(gfx::ToEnclosingRect(unscaled_visual_rect)));
  }
  return {LayoutUnit(unscaled_visual_rect.right()),
          LayoutUnit(unscaled_visual_rect.bottom())};
}

float SvgTextLayoutAlgorithm::ScalingFactorAt(
    const ItemWithOffsetList& items,
    uint32_t addressable_index) const {
  return items[result_[addressable_index].item_index]->SvgScalingFactor();
}

bool SvgTextLayoutAlgorithm::IsFirstCharacterInTextPath(uint32_t index) const {
  if (!result_[index].anchored_chunk) {
    return false;
  }
  return std::ranges::contains(inline_node_.SvgNodeData().text_path_range_list,
                               index, &SvgTextContentRange::start_index);
}

}  // namespace mitto
