// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The inline boxes open while a line is placed: their fonts and line heights,
// where `vertical-align` puts them, and the box fragments they make.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_box_state.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_box_state.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_BOX_STATE_H_
#define MITTO_LAYOUT_INLINE_INLINE_BOX_STATE_H_

#include <stdint.h>

#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/font_baseline.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace fonts {
class Font;
class ShapeResult;
}  // namespace fonts

class ComputedStyle;
class ConstraintSpace;
class InlineItem;
class InlineNode;
class LayoutObject;
class LayoutResult;
class LineInfo;
class LogicalLineItems;
class StyleFont;
struct InlineItemResult;
struct LogicalRubyColumn;

// Fragments that require the layout position/size of ancestor are packed in
// this struct.
struct PendingPositions {
  uint32_t fragment_start;
  uint32_t fragment_end;
  FontHeight metrics;
  EVerticalAlign vertical_align;
};

// Represents the current box while InlineLayoutAlgorithm performs layout.
// Used 1) to cache common values for a box, and 2) to layout a box.
struct InlineBoxState {
  CPPGC_DISALLOW_NEW();

 public:
  InlineBoxState();
  // A list on the heap copies its values.
  InlineBoxState(const InlineBoxState&);
  InlineBoxState& operator=(const InlineBoxState&);
  ~InlineBoxState();

  void Trace(cppgc::Visitor* visitor) const;

  // Takes the style, and in a <text> its font as large as the screen shows the
  // text of `layout_object`.
  void ResetStyle(const ComputedStyle& style_ref,
                  bool is_svg,
                  const LayoutObject& layout_object);

  // True if this box has a metrics, including pending ones. Pending metrics
  // will be activated in |EndBoxState()|.
  bool HasMetrics() const {
    return !metrics.IsEmpty() || !pending_descendants.empty();
  }

  // Compute text metrics for a box. All text in a box share the same
  // metrics.
  // The computed metrics is included into the line height of the current box.
  void ComputeTextMetrics(const ComputedStyle& styleref,
                          const fonts::Font& fontref,
                          FontBaseline ifc_baseline);
  void EnsureTextMetrics(const ComputedStyle& styleref,
                         const fonts::Font& fontref,
                         FontBaseline ifc_baseline);
  void ResetTextMetrics();

  void AccumulateUsedFonts(const fonts::ShapeResult& shape_result);

  // 'text-top' offset for 'vertical-align'.
  LayoutUnit TextTop(FontBaseline baseline_type) const;

  // Returns if the text style can be added without open-tag.
  // Text with different font or vertical-align needs to be wrapped with an
  // inline box.
  bool CanAddTextOfStyle(const ComputedStyle&) const;

  // Adjust the over and under edges of `metrics` for `text-box-edge`.
  static void AdjustEdges(const ComputedStyle& style,
                          const fonts::Font& font,
                          FontBaseline baseline_type,
                          bool should_apply_over,
                          bool should_apply_under,
                          FontHeight& metrics);

  // How far `text-emphasis` marks reach over or under a text of the style, or
  // Empty() if it has none.
  static FontHeight ComputeEmphasisMarkOutsets(const ComputedStyle& style);

  uint32_t fragment_start = 0;
  cppgc::Member<const InlineItem> item;
  raw_ptr<const ComputedStyle> style;
  scoped_refptr<const StyleFont> scaled_font;
  // The style's, or in a <text> that of `scaled_font`.
  raw_ptr<const fonts::Font> font;
  // How much larger than the style's the scaled font is.
  float scaling_factor = 1.0f;

  // The united metrics for the current box. This includes all objects in this
  // box, including descendants, and adjusted by placement properties such as
  // 'vertical-align'.
  FontHeight metrics = FontHeight::Empty();

  // The metrics of the font for this box. This includes leadings as specified
  // by the 'line-height' property.
  FontHeight text_metrics = FontHeight::Empty();

  // The distance between the text-top and the baseline for this box. The
  // text-top does not include leadings.
  LayoutUnit text_top;

  // The height of the text fragments.
  LayoutUnit text_height;

  // What `alignment-baseline` says, which only a <text> goes by.
  FontBaseline alignment_type = kAlphabeticBaseline;

  // These values are to create a box fragment. Set only when needs_box_fragment
  // is set.
  bool has_start_edge = false;
  bool has_end_edge = false;
  LineBoxStrut margins;
  LineBoxStrut borders;
  LineBoxStrut padding;

  std::vector<PendingPositions> pending_descendants;
  bool include_used_fonts = false;
  bool has_box_placeholder = false;
  bool needs_box_fragment = false;
  bool is_svg_text = false;
};

// Whether a line takes the heights of its texts, as in no quirks mode.
enum class LineHeightMode : uint8_t {
  kNormal,
  // Quirks mode: text takes no line height until an inline box with borders,
  // padding or a font size of its own needs it.
  kQuirk,
};

// Represents the inline tree structure. This class provides:
// 1) Allow access to fragments belonging to the current box.
// 2) Performs layout when the positin/size of a box was computed.
// 3) Cache common values for a box.
class InlineLayoutStateStack {
  CPPGC_DISALLOW_NEW();

 public:
  InlineLayoutStateStack();
  InlineLayoutStateStack(const InlineLayoutStateStack&) = delete;
  InlineLayoutStateStack& operator=(const InlineLayoutStateStack&) = delete;
  ~InlineLayoutStateStack();

  void Trace(cppgc::Visitor* visitor) const;

  // The box state for the line box.
  InlineBoxState& LineBoxState() { return stack_.front(); }

  void SetIsEmptyLine(bool is_empty_line) { is_empty_line_ = is_empty_line; }

  // Initialize the box state stack for a new line.
  // @return The initial box state for the line.
  InlineBoxState* OnBeginPlaceItems(const InlineNode& node,
                                    const LineInfo& line_info,
                                    FontBaseline baseline_type,
                                    LineHeightMode line_height_mode,
                                    LogicalLineItems* line_box);

  // Push a box state stack.
  InlineBoxState* OnOpenTag(const ConstraintSpace&,
                            const InlineItem&,
                            const InlineItemResult&,
                            FontBaseline baseline_type,
                            const LogicalLineItems&);
  // This variation adds a box placeholder to |line_box|.
  InlineBoxState* OnOpenTag(const ConstraintSpace&,
                            const InlineItem&,
                            const InlineItemResult&,
                            FontBaseline baseline_type,
                            LogicalLineItems* line_box);

  // Pop a box state stack.
  InlineBoxState* OnCloseTag(const ConstraintSpace& space,
                             LogicalLineItems*,
                             InlineBoxState*,
                             FontBaseline);

  // Compute all the pending positioning at the end of a line.
  void OnEndPlaceItems(const ConstraintSpace& space,
                       LogicalLineItems*,
                       FontBaseline);

  void OnBlockInInline(const FontHeight& metrics, LogicalLineItems* line_box);

  LogicalRubyColumn& CreateRubyColumn();
  LogicalRubyColumn& RubyColumnAt(uint32_t index) {
    return *ruby_column_list_[index];
  }
  HeapValueVector<cppgc::Member<LogicalRubyColumn>>& RubyColumnList() {
    return ruby_column_list_;
  }
  const HeapValueVector<cppgc::Member<LogicalRubyColumn>>& RubyColumnList()
      const {
    return ruby_column_list_;
  }
  void ClearRubyColumnList() { ruby_column_list_.resize(0); }

  bool HasBoxFragments() const { return !box_data_list_.empty(); }

  // Returns a pair of line-over margin and line-under margin if the outermost
  // element has non-zero block-axis margin, border, or padding.
  std::optional<std::pair<LayoutUnit, LayoutUnit>>
  AnnotationBoxBlockAxisMargins() const;

  // Notify when child is inserted at |index| to adjust child indexes.
  void ChildInserted(uint32_t index);

  // This class keeps indexes to fragments in the line box, and that only
  // appending is allowed. Call this function to move all such data to the line
  // box, so that outside of this class can reorder fragments in the line box.
  void PrepareForReorder(LogicalLineItems*);

  // When reordering was complete, call this function to re-construct the box
  // data from the line box. Callers must call |PrepareForReorder()| before
  // reordering.
  void UpdateAfterReorder(LogicalLineItems*);

  // Compute inline positions of fragments and boxes.
  LayoutUnit ComputeInlinePositions(LogicalLineItems*,
                                    LayoutUnit position,
                                    bool ignore_box_margin_border_padding);

  // This should be called when the corresponding LogicalLineItems are moved in
  // the block direction, and should be called before CreateBoxFragments().
  // This is necessary only for annotation lines, which requires to move its
  // LogicalLineItems in the block direction before calling
  // CreateBoxFragments().
  void MoveBoxDataInBlockDirection(LayoutUnit diff);
  // Same for the inline direction.
  void MoveBoxDataInInlineDirection(LayoutUnit diff);

  // Apply relative positioning to the line box items. `parent_offset` is that
  // of the base of an annotation's line, or null for the line itself.
  void ApplyRelativePositioning(const ConstraintSpace&,
                                LogicalLineItems*,
                                const LogicalOffset* parent_offset);

  // Create box fragments. This function turns a flat list of children into
  // a box tree.
  void CreateBoxFragments(const ConstraintSpace&,
                          LogicalLineItems*,
                          LayoutUnit line_box_line_height,
                          bool is_opaque);

  // Data for a box fragment. See AddBoxFragmentPlaceholder().
  // This is a transient object only while building a line box.
  struct BoxData {
    CPPGC_DISALLOW_NEW();

   public:
    BoxData();
    BoxData(uint32_t start,
            uint32_t end,
            const InlineItem* item,
            LogicalSize size);
    BoxData(const BoxData& other, uint32_t start, uint32_t end);
    BoxData(const BoxData&);
    BoxData& operator=(const BoxData&);
    ~BoxData();

    void SetFragmentRange(uint32_t start_index, uint32_t end_index) {
      fragment_start = start_index;
      fragment_end = end_index;
    }

    // The range of child fragments this box contains.
    uint32_t fragment_start = 0;
    uint32_t fragment_end = 0;
    // Ruby columns in the above range.
    HeapValueVector<cppgc::Member<LogicalRubyColumn>> ruby_column_list;

    cppgc::Member<const InlineItem> item;
    LogicalRect rect;

    bool has_line_left_edge = false;
    bool has_line_right_edge = false;
    LineBoxStrut borders;
    LineBoxStrut padding;
    // |CreateBoxFragment()| needs margin, border+padding, and the sum of them.
    LayoutUnit margin_line_over;
    LayoutUnit margin_line_under;
    LayoutUnit margin_line_left;
    LayoutUnit margin_line_right;
    LayoutUnit margin_border_padding_line_left;
    LayoutUnit margin_border_padding_line_right;

    uint32_t parent_box_data_index = 0;
    uint32_t fragmented_box_data_index = 0;

    void UpdateFragmentEdges(base::span<BoxData> list);

    const LayoutResult* CreateBoxFragment(const ConstraintSpace&,
                                          LogicalLineItems*,
                                          LayoutUnit line_box_line_height,
                                          bool is_opaque = false);

    void Trace(cppgc::Visitor* visitor) const;
  };

 private:
  // End of a box state, either explicitly by close tag, or implicitly at the
  // end of a line.
  void EndBoxState(const ConstraintSpace&,
                   uint32_t stack_index,
                   LogicalLineItems*,
                   FontBaseline);

  void AddBoxFragmentPlaceholder(InlineBoxState*,
                                 LogicalLineItems*,
                                 FontBaseline,
                                 bool has_non_empty_inline_box_start);
  void AddBoxData(const ConstraintSpace&,
                  const InlineBoxState*,
                  LogicalLineItems*);

  enum PositionPending { kPositionNotPending, kPositionPending };

  // Compute vertical position for the 'vertical-align' property.
  // The timing to apply varies by values; some values apply at the layout of
  // the box was computed. Other values apply when the layout of the parent or
  // the line box was computed.
  // https://www.w3.org/TR/CSS22/visudet.html#propdef-vertical-align
  // https://www.w3.org/TR/css-inline-3/#propdef-vertical-align
  PositionPending ApplyBaselineShift(uint32_t stack_index,
                                     LogicalLineItems*,
                                     FontBaseline);

  // How far `alignment-baseline` moves a box in a <text>.
  LayoutUnit ComputeAlignmentBaselineShift(uint32_t stack_index) const;

  // Compute the metrics for when 'vertical-align' is 'top' and 'bottom' from
  // |pending_descendants|.
  FontHeight MetricsForTopAndBottomAlign(const InlineBoxState&,
                                         const LogicalLineItems&) const;

  // Updates |box_data_list_| from |line_box|. |line_box| must use the same
  // |BoxData| index as |box_data_list_| for its |box_data_index|.
  uint32_t UpdateBoxDataFragmentRange(
      LogicalLineItems*,
      uint32_t index,
      HeapValueVector<BoxData>* fragmented_boxes);

  // Update edges of fragmented boxes.
  void UpdateFragmentedBoxDataEdges(HeapValueVector<BoxData>* fragmented_boxes);

  HeapValueVector<InlineBoxState> stack_;
  HeapValueVector<BoxData> box_data_list_;
  HeapValueVector<cppgc::Member<LogicalRubyColumn>> ruby_column_list_;

  bool is_empty_line_ = false;
  bool has_block_in_inline_ = false;
  bool is_svg_text_ = false;
};

// Represents a ruby column.  This associates LogicalLineItems for a ruby-base
// and LogicalLineItems for a ruby-text.
struct LogicalRubyColumn final
    : public cppgc::GarbageCollected<LogicalRubyColumn> {
  LogicalRubyColumn();
  LogicalRubyColumn(const LogicalRubyColumn&) = delete;
  LogicalRubyColumn& operator=(const LogicalRubyColumn&) = delete;
  ~LogicalRubyColumn();

  void Trace(cppgc::Visitor* visitor) const;

  uint32_t EndIndex() const { return start_index + size; }
  // Nested <ruby>s in `annotation_items`.
  HeapValueVector<cppgc::Member<LogicalRubyColumn>>& RubyColumnList() {
    return state_stack.RubyColumnList();
  }
  const HeapValueVector<cppgc::Member<LogicalRubyColumn>>& RubyColumnList()
      const {
    return state_stack.RubyColumnList();
  }

  // Start index of a ruby-base for the corresponding LogicalLineItems.
  uint32_t start_index = 0;
  // The number of ruby-base items in the corresponding LogicalLineItems.
  uint32_t size = 0;
  // Inset values applied after bidi reorder.
  std::pair<LayoutUnit, LayoutUnit> base_insets;

  cppgc::Member<LogicalLineItems> annotation_items;

  // Height of ruby annotations in this column, accumulated recursively from
  // nested columns before line layout. Represents the height of the annotations
  // themselves.
  FontHeight annotation_metrics;

  // Exact margin of ruby annotations measured from the baseline after line
  // layout. Represents the physical bounding box height of the annotations
  // including line alignment shifts. Used for text-emphasis mark layout.
  FontHeight layout_annotation_metrics;

  // `ruby-position` property value.
  RubyPosition ruby_position = RubyPosition::kOver;

  InlineLayoutStateStack state_stack;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_BOX_STATE_H_
