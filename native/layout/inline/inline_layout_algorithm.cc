// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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

#include "mitto/layout/inline/inline_layout_algorithm.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/dcheck_is_on.h"
#include "mitto/dom/document.h"
#include "mitto/fonts/font.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/layout_opportunity.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/floats_utils.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/justification_utils.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_breaker.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/line_truncator.h"
#include "mitto/layout/inline/line_widths.h"
#include "mitto/layout/inline/logical_line_builder.h"
#include "mitto/layout/inline/logical_line_container.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/inline/paragraph_line_breaker.h"
#include "mitto/layout/inline/ruby_utils.h"
#include "mitto/layout/inline/score_line_break_context.h"
#include "mitto/layout/inline/score_line_breaker.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/positioned_float.h"
#include "mitto/layout/relative_utils.h"
#include "mitto/layout/space_utils.h"
#include "mitto/layout/unpositioned_float.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"

namespace mitto {

namespace {

// This class provides hooks to switch between the default line breaker,
// `text-wrap: balance`, and `text-wrap: pretty`.
class LineBreakStrategy {
  CPPGC_STACK_ALLOCATED();

 public:
  LineBreakStrategy(InlineChildLayoutContext* context,
                    const InlineNode& node,
                    const ComputedStyle& block_style,
                    const InlineBreakToken* break_token,
                    const ColumnSpannerPath* column_spanner_path) {
    if (column_spanner_path) {
      return;
    }
    const TextWrapStyle text_wrap = block_style.GetTextWrapStyle();
    if (text_wrap == TextWrapStyle::kBalance) [[unlikely]] {
      score_line_break_context_ = context->GetScoreLineBreakContext();
      initiate_balancing_ = !break_token;
      if (initiate_balancing_) {
        DCHECK(!score_line_break_context_ ||
               score_line_break_context_->IsActive());
        use_score_line_break_ = score_line_break_context_;
      }
    } else if (text_wrap == TextWrapStyle::kPretty) [[unlikely]] {
      score_line_break_context_ = context->GetScoreLineBreakContext();
      use_score_line_break_ =
          score_line_break_context_ && score_line_break_context_->IsActive();
    } else {
      DCHECK(text_wrap == TextWrapStyle::kAuto ||
             text_wrap == TextWrapStyle::kStable);
    }
#if EXPENSIVE_DCHECKS_ARE_ON()
    // `ScoreLineBreakContext()` must be null if `IsScoreLineBreakDisabled()`,
    // see `NeedsOptimalInlineChildLayoutContext()`, but the opposite may not be
    // true because some callsites such as MathML don't setup the context for
    // the score line breaker.
    DCHECK(!context->GetScoreLineBreakContext() ||
           !node.IsScoreLineBreakDisabled());
    DCHECK(!use_score_line_break_ || !node.IsScoreLineBreakDisabled());
#endif  // EXPENSIVE_DCHECKS_ARE_ON()
  }
  LineBreakStrategy(const LineBreakStrategy&) = delete;
  LineBreakStrategy& operator=(const LineBreakStrategy&) = delete;

  bool NeedsToPrepare() const {
    return initiate_balancing_ || use_score_line_break_;
  }

  void Prepare(InlineChildLayoutContext* context,
               const InlineNode& node,
               const ConstraintSpace& space,
               base::span<const LayoutOpportunity> opportunities,
               const LineLayoutOpportunity& line_opportunity,
               const LeadingFloats& leading_floats,
               const InlineBreakToken* break_token,
               ExclusionSpace* exclusion_space) {
    if (initiate_balancing_) {
      Balance(context, node, space, opportunities, line_opportunity,
              leading_floats, break_token, exclusion_space);
    } else if (use_score_line_break_) {
      Optimize(node, space, opportunities, leading_floats, break_token,
               exclusion_space);
    }
  }

  void SetupLineBreaker(InlineChildLayoutContext* context,
                        LineBreaker& line_breaker) {
    if (const std::optional<LayoutUnit>& balanced_available_width =
            context->BalancedAvailableWidth()) [[unlikely]] {
      DCHECK(!score_line_break_context_ ||
             !score_line_break_context_->CurrentLineBreakPoint());
      line_breaker.OverrideAvailableWidth(*balanced_available_width);
    } else if (score_line_break_context_) [[unlikely]] {
      if (const LineBreakPoint* break_point =
              score_line_break_context_->CurrentLineBreakPoint()) {
        line_breaker.SetBreakAt(*break_point);
      }
    }
  }

  void DidCreateLine(bool is_end_paragraph) {
    if (score_line_break_context_) [[unlikely]] {
      score_line_break_context_->DidCreateLine(is_end_paragraph);
    }
  }

 private:
  // Blink also times these for its histograms.
  void Balance(InlineChildLayoutContext* context,
               const InlineNode& node,
               const ConstraintSpace& space,
               const base::span<const LayoutOpportunity>& opportunities,
               const LineLayoutOpportunity& line_opportunity,
               const LeadingFloats& leading_floats,
               const InlineBreakToken* break_token,
               ExclusionSpace* exclusion_space) {
    // `initiate_balancing` should have checked these conditions.
    DCHECK(!context->BalancedAvailableWidth());
    DCHECK_GT(opportunities.size(), 0u);
    DCHECK(!opportunities.back().HasShapeExclusions());

    // Try `ScoreLineBreaker` first if it's applicable.
    if (use_score_line_break_ && score_line_break_context_->IsActive()) {
      DCHECK(score_line_break_context_->GetLineBreakPoints().empty());
      DCHECK_EQ(score_line_break_context_->LineBreakPointsIndex(), 0u);
      LineWidths line_widths;
      if (line_widths.Set(node, opportunities)) {
        ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                                   exclusion_space);
        optimizer.BalanceBreakPoints(leading_floats,
                                     *score_line_break_context_);
        if (!score_line_break_context_->GetLineBreakPoints().empty()) {
          return;
        }
      }
      // Fallback to the bisection if `ScoreLineBreaker` failed.
    }

    // Then try the bisection algorithm.
    // Exclusions and negative inline sizes are not supported.
    if (opportunities.size() == 1 &&
        line_opportunity.AvailableInlineSize() > LayoutUnit()) {
      if (const std::optional<LayoutUnit> balanced_available_width =
              ParagraphLineBreaker::AttemptParagraphBalancing(
                  node, space, line_opportunity)) {
        context->SetBalancedAvailableWidth(balanced_available_width);
        if (score_line_break_context_) {
          score_line_break_context_->GetLineInfoList().Clear();
        }
        return;
      }
    }
  }

  void Optimize(const InlineNode& node,
                const ConstraintSpace& space,
                const base::span<const LayoutOpportunity>& opportunities,
                const LeadingFloats& leading_floats,
                const InlineBreakToken* break_token,
                ExclusionSpace* exclusion_space) {
    DCHECK(score_line_break_context_->GetLineBreakPoints().empty());
    DCHECK_EQ(score_line_break_context_->LineBreakPointsIndex(), 0u);
    if (!score_line_break_context_->IsActive()) [[unlikely]] {
      return;
    }
    LineWidths line_widths;
    if (!line_widths.Set(node, opportunities, break_token)) [[unlikely]] {
      // The next line may have less opportunities that keep running, without
      // suspending the context.
      return;
    }
    ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                               exclusion_space);
    optimizer.OptimalBreakPoints(leading_floats, *score_line_break_context_);
  }

  bool initiate_balancing_ = false;
  bool use_score_line_break_ = false;
  ScoreLineBreakContext* score_line_break_context_ = nullptr;
};

// text-overflow only applies to block containers.
bool CanApplyTextOverflow(const LayoutObject& object) {
  return object.IsLayoutBlockFlow() && object.Style().IsDisplayBlockContainer();
}

// Blink's LayoutBlockFlow::ShouldTruncateOverflowingText().
//
// Blink takes the box that scrolls the text from the inner editor of a text
// control, which comes with the boxes of text controls, and does not truncate
// the text that holds the selection's focus; neither is here yet.
bool ShouldTruncateOverflowingText(const LayoutBlockFlow& block) {
  // The object owning the text-overflow style and the object that actually
  // scrolls the text are usually the same, but not for a <textarea>.
  const LayoutObject* style_object = &block;
  if (block.IsAnonymousBlockFlow()) {
    const LayoutObject* parent = block.Parent();
    if (!parent || !CanApplyTextOverflow(*parent)) {
      return false;
    }
    style_object = parent;
  }
  const LayoutObject* scroll_object = style_object;
  if (!scroll_object->HasNonVisibleOverflow() ||
      style_object->Style().TextOverflow().IsClip()) {
    return false;
  }
  return true;
}

void PlaceRelativePositionedItems(const ConstraintSpace& constraint_space,
                                  LogicalLineItems* line_box) {
  for (LogicalLineItem& child : *line_box) {
    const PhysicalFragment* physical_fragment = child.GetPhysicalFragment();
    if (!physical_fragment) {
      continue;
    }
    child.rect.offset += ComputeRelativeOffsetForInline(
        constraint_space, physical_fragment->Style());
  }
}

LayoutUnit AdjustLineOffsetForHanging(LineInfo* line_info) {
  if (IsLtr(line_info->BaseDirection())) {
    return LayoutUnit();
  }

  // If there are any hanging spaces, the starting position of the line must be
  // offset by the width of the hanging spaces so that the text starts at
  // line_offset.
  return -line_info->HangWidth();
}

}  // namespace

InlineLayoutAlgorithm::InlineLayoutAlgorithm(
    InlineNode inline_node,
    const ConstraintSpace& space,
    const InlineBreakToken* break_token,
    const ColumnSpannerPath* column_spanner_path,
    InlineChildLayoutContext* context)
    : LayoutAlgorithm(inline_node,
                      &inline_node.Style(),
                      space,
                      // Use LTR direction since inline layout handles bidi by
                      // itself and lays out in visual order.
                      TextDirection::kLtr,
                      break_token),
      box_states_(nullptr),
      context_(context),
      column_spanner_path_(column_spanner_path),
      baseline_type_(inline_node.Style().GetFontBaseline()),
      quirks_mode_(!inline_node.GetDocument().InNoQuirksMode()) {
  DCHECK(context);
}

// Define the destructor here, so that we can forward-declare more in the
// header.
InlineLayoutAlgorithm::~InlineLayoutAlgorithm() = default;

// Prepare InlineLayoutStateStack for a new line.
void InlineLayoutAlgorithm::PrepareBoxStates(
    const LineInfo& line_info,
    const InlineBreakToken* break_token) {
  // Use the initial box states if no break token; i.e., a line from the start.
  if (!break_token) {
    box_states_ = context_->ResetBoxStates();
    return;
  }

  // Check if the box states in InlineChildLayoutContext is valid for this line.
  // If the previous line was ::first-line, always rebuild because box states
  // have ::first-line styles.
  const InlineItems& items = line_info.ItemsData().items;
  if (!break_token->UseFirstLineStyle()) {
    box_states_ = context_->BoxStatesIfValidForItemIndex(
        items, break_token->StartItemIndex());
    if (box_states_) {
      return;
    }
  }

  // If not, rebuild the box states for the break token.
  box_states_ = context_->ResetBoxStates();
  LogicalLineBuilder(Node(), GetConstraintSpace(), break_token, box_states_,
                     context_)
      .RebuildBoxStates(line_info, 0u, break_token->StartItemIndex());
}

InlineLayoutAlgorithm::LineClampState InlineLayoutAlgorithm::GetLineClampState(
    const LineInfo* line_info) const {
  // Blink hides the lines past the clamp point only for `line-clamp`, whose
  // feature 157 does not turn on, and shows those of `-webkit-line-clamp`.
  const std::optional<int> lines_until_clamp =
      GetConstraintSpace().LinesUntilClamp();

  // Line clamp can't be enabled on a block-in-inline.
  if (!(line_info && line_info->IsBlockInInline()) && lines_until_clamp &&
      *lines_until_clamp == 1) {
    return LineClampState::kLineClampEllipsis;
  }
  if (line_info && !line_info->IsBlockInInline() && line_info->HasOverflow() &&
      ShouldTruncateOverflowingText(*Node().GetLayoutBlockFlow())) {
    return LineClampState::kTextOverflowEllipsis;
  }

  return LineClampState::kShow;
}

void InlineLayoutAlgorithm::CreateLine(const LineLayoutOpportunity& opportunity,
                                       LineInfo* line_info,
                                       LogicalLineContainer* line_container) {
  LogicalLineItems* line_box = &line_container->BaseLine();

  // Apply justification before placing items, because it affects size/position
  // of items, which are needed to compute inline static positions.
  const LayoutUnit line_offset_for_text_align = ApplyTextAlign(line_info);

  // Clear the current line without releasing the buffer.
  line_container->Shrink();

  LogicalLineBuilder line_builder(Node(), GetConstraintSpace(), GetBreakToken(),
                                  box_states_, context_);
  line_builder.CreateLine(line_info, line_box, this);

  const LayoutUnit hang_width = line_info->HangWidth();
  const LayoutUnit position = AdjustLineOffsetForHanging(line_info);
  LayoutUnit inline_size = box_states_->ComputeInlinePositions(
      line_box, position, line_info->IsBlockInInline());
  if (hang_width) [[unlikely]] {
    // If we've shifted the line items the inline-size is already correct.
    if (position == LayoutUnit()) {
      inline_size -= hang_width;
    }
    container_builder_.SetHangInlineSize(hang_width);
  }

  // Force an editable empty line or a line with ruby annotations to have
  // metrics, so that is has a height.
  if (line_info->HasLineEvenIfEmpty() || !box_states_->RubyColumnList().empty())
      [[unlikely]] {
    box_states_->LineBoxState().EnsureTextMetrics(
        line_info->LineStyle(), *box_states_->LineBoxState().font,
        baseline_type_);
  }

  const FontHeight& line_box_metrics = box_states_->LineBoxState().metrics;

  if ((Node().HasRuby() || Node().HasTextEmphasis()) &&
      !line_info->IsEmptyLine()) [[unlikely]] {
    std::optional<FontHeight> annotation_metrics;
    HeapValueVector<cppgc::Member<LogicalRubyColumn>>& column_list =
        box_states_->RubyColumnList();
    if (!column_list.empty()) {
      UpdateRubyColumnInlinePositions(*line_box, inline_size, column_list);
      RubyBlockPositionCalculator calculator;
      calculator.GroupLines(column_list)
          .PlaceLines(*line_box, line_box_metrics)
          .AddLinesTo(*line_container);
      annotation_metrics = calculator.AnnotationMetrics();
      calculator.UpdateColumnLayoutAnnotationMetrics(column_list);
    }

    SetTextEmphasisAnnotationMetrics(column_list, *line_box);
    line_info->SetAnnotationBlockStartAdjustment(SetAnnotationOverflow(
        *line_info, *line_box, line_box_metrics, annotation_metrics));
  } else if (GetConstraintSpace().ContainsAnnotations() &&
             line_info->IsLastLine() && !line_info->IsEmptyLine()) {
    line_info->SetAnnotationBlockStartAdjustment(SetAnnotationOverflow(
        *line_info, *line_box, line_box_metrics, std::nullopt));
  }

  // Truncate the line if:
  //  - 'text-overflow: ellipsis' is set and we *aren't* a line-clamp context.
  //  - If we've reached the line-clamp limit.
  //
  // Blink breaks the last line that `-webkit-line-clamp` shows with room for
  // its ellipsis only with a feature that 157 does not turn on, so it
  // truncates that line too.
  const LineClampState line_clamp_state = GetLineClampState(line_info);
  if (line_clamp_state == LineClampState::kTextOverflowEllipsis ||
      line_clamp_state == LineClampState::kLineClampEllipsis) [[unlikely]] {
    DCHECK(!line_info->IsBlockInInline());
    LineTruncator truncator(
        *line_info,
        /*is_ellipsis_caused_by_line_clamp=*/line_clamp_state ==
            LineClampState::kLineClampEllipsis);
    inline_size = truncator.TruncateLine(inline_size, line_box, box_states_);
  }

  // Negative margins can make the position negative, but the inline size is
  // always positive or 0.
  inline_size = inline_size.ClampNegativeToZero();

  if (line_info->IsBlockInInline()) {
    container_builder_.SetBfcLineOffset(
        GetConstraintSpace().GetBfcOffset().line_offset);
  } else {
    // Other 'text-align' values than 'justify' move line boxes as a whole, but
    // indivisual items do not change their relative position to the line box.
    LayoutUnit bfc_line_offset =
        line_info->GetBfcOffset().line_offset + line_offset_for_text_align;

    if (IsLtr(line_info->BaseDirection())) {
      bfc_line_offset += line_info->TextIndent();
    }

    container_builder_.SetBfcLineOffset(bfc_line_offset);
  }

  // Place out-of-flow positioned objects.
  // This adjusts the LogicalLineItem::offset member to contain
  // the static position of the OOF positioned children relative to the linebox.
  if (line_builder.HasOutOfFlowPositionedItems()) {
    DCHECK(!line_info->IsBlockInInline());
    PlaceOutOfFlowObjects(*line_info, line_box_metrics, line_box);
  }

  // Place floating objects.
  // This adjusts the  LogicalLineItem::offset member to
  // contain the position of the float relative to the linebox.
  // Additionally it will perform layout on any unpositioned floats which
  // needed the line height to correctly determine their final position.
  if (line_builder.HasFloatingItems()) {
    DCHECK(!line_info->IsBlockInInline());
    PlaceFloatingObjects(line_box_metrics, opportunity,
                         line_info->AnnotationBlockStartAdjustment(), line_info,
                         line_box);
  }

  // Apply any relative positioned offsets to *items* which have relative
  // positioning, (atomic-inlines, and floats). This will only move the
  // individual item.
  if (line_builder.HasRelativePositionedItems()) {
    PlaceRelativePositionedItems(GetConstraintSpace(), line_box);
  }
  for (const LogicalLineContainer::AnnotationLine& annotation_line :
       line_container->AnnotationLineList()) {
    PlaceRelativePositionedItems(GetConstraintSpace(),
                                 annotation_line.line_items.Get());
  }

  // Apply any relative positioned offsets to any boxes (and their children).
  box_states_->ApplyRelativePositioning(GetConstraintSpace(), line_box,
                                        /*parent_offset=*/nullptr);

  // Create box fragments if needed. After this point forward, |line_box| is a
  // tree structure.
  // The individual children don't move position within the |line_box|, rather
  // the children have their layout_result, fragment, (or similar) set to null,
  // creating a "hole" in the array.
  box_states_->CreateBoxFragments(GetConstraintSpace(), line_box,
                                  line_box_metrics.LineHeight(),
                                  line_info->IsBlockInInline());
  box_states_->ClearRubyColumnList();

  // Update item index of the box states in the context.
  context_->SetItemIndex(line_info->ItemsData().items,
                         line_info->EndItemIndex());

  if (line_info->UseFirstLineStyle()) {
    container_builder_.SetStyleVariant(StyleVariant::kFirstLine);
  }

  // Even if we have something in-flow, it may just be empty items that
  // shouldn't trigger creation of a line. Exit now if that's the case.
  if (line_info->IsEmptyLine()) {
    return;
  }

  if (!line_box_metrics.IsEmpty()) {
    container_builder_.SetMetrics(line_box_metrics);
  }

  const ConstraintSpace& space = GetConstraintSpace();
  if (space.ShouldTextBoxTrimNodeStart() || space.ShouldTextBoxTrimNodeEnd() ||
      space.ShouldTextBoxTrimFragmentainerStart() ||
      space.ShouldTextBoxTrimFragmentainerEnd() ||
      space.ShouldTextBoxTrimInsideWhenLineClamp()) [[unlikely]] {
    // Blink also counts a line that `line-clamp` cuts by height, whose feature
    // 157 does not turn on.
    const std::optional<int> lines_until_clamp = space.LinesUntilClamp();
    const bool is_truncated = lines_until_clamp && *lines_until_clamp == 1;
    ApplyTextBoxTrim(*line_info, is_truncated);
  }

  // |container_builder_| is already set up by |PlaceBlockInInline|.
  if (line_info->IsBlockInInline()) {
    return;
  }

  // Up until this point, children are placed so that the dominant baseline is
  // at 0. Move them to the final baseline position, and set the logical top of
  // the line box to the line top.
  //
  // For SVG <text>, the block offset of the initial 'current text position'
  // should be 0. As for the inline offset, see
  // SvgTextLayoutAttributesBuilder::Build().
  //
  // For text-combine-upright:all, the block offset should be zero to make
  // combined text in 1em x 1em box.
  if (Node().IsTextCombine()) [[unlikely]] {
    // The effective size of combined text is 1em square[1]
    // [1] https://drafts.csswg.org/css-writing-modes-3/#text-combine-layout
    const LayoutUnit one_em = Node().Style().ComputedFontSizeAsFixed();
    inline_size = std::min(inline_size, one_em);
  } else if (!Node().IsSvgText()) {
    // Convert baseline relative block offset of `LogicalLineItem::rect` to
    // to line box relative block offset.
    line_container->MoveInBlockDirection(line_box_metrics.ascent);
  }

  container_builder_.SetInlineSize(inline_size);
}

// Blink scales the trimmed metrics of a line of `text-fit`, and cancels the
// adjustment of the block start for the initial letter, which come with them.
void InlineLayoutAlgorithm::ApplyTextBoxTrim(LineInfo& line_info,
                                             bool is_truncated) {
  const ConstraintSpace& space = GetConstraintSpace();
  if (line_info.BlockInInlineLayoutResult()) {
    // If this is a wrapper line of a block-in-inline, any trimming takes place
    // on a line box inside that block. Nothing to do here.
    return;
  }

  const bool should_apply_start = (space.ShouldTextBoxTrimNodeStart() &&
                                   line_info.IsFirstFormattedLine()) ||
                                  space.ShouldTextBoxTrimFragmentainerStart();
  const bool should_apply_end =
      (space.ShouldTextBoxTrimNodeEnd() && !line_info.GetBreakToken()) ||
      (space.ShouldTextBoxTrimInsideWhenLineClamp() && is_truncated) ||
      space.ShouldForceTextBoxTrimEnd();
  if (!should_apply_start && !should_apply_end) {
    return;
  }

  const ComputedStyle& line_style = line_info.LineStyle();
  const bool is_flipped_line = line_style.IsFlippedLinesWritingMode();
  bool should_apply_over = should_apply_start;
  bool should_apply_under = should_apply_end;
  if (is_flipped_line) [[unlikely]] {
    should_apply_over = should_apply_end;
    should_apply_under = should_apply_start;
  }

  const FontHeight line_box_metrics = container_builder_.Metrics();
  FontHeight intrinsic_metrics = line_box_metrics;
  InlineBoxState::AdjustEdges(line_style, line_style.GetFont()->GetFont(),
                              baseline_type_, should_apply_over,
                              should_apply_under, intrinsic_metrics);

  if (should_apply_start) {
    // Apply `text-box-trim: start` if this is the first formatted line.
    LayoutUnit offset_for_trimming_box;
    if (is_flipped_line) [[unlikely]] {
      offset_for_trimming_box =
          intrinsic_metrics.descent - line_box_metrics.descent;
    } else {
      offset_for_trimming_box =
          intrinsic_metrics.ascent - line_box_metrics.ascent;
    }
    container_builder_.SetLineBoxBfcBlockOffset(
        container_builder_.LineBoxBfcBlockOffset()
            ? offset_for_trimming_box +
                  container_builder_.LineBoxBfcBlockOffset().value()
            : offset_for_trimming_box);

    // Cancel adjusting the block start for the Ruby annotation. The use of the
    // `text-box-trim` accepts the risk of collisions for the finer control of
    // the alignment of the body text in the block direction.
    line_info.SetAnnotationBlockStartAdjustment(LayoutUnit());
  }

  if (should_apply_end) {
    container_builder_.SetIsBlockEndTrimmableLine();
    // Ask the block layout algorithm to trim the end of the line box.
    LayoutUnit block_end_to_be_trimmed;
    if (is_flipped_line) [[unlikely]] {
      block_end_to_be_trimmed =
          line_box_metrics.ascent - intrinsic_metrics.ascent;
    } else {
      block_end_to_be_trimmed =
          line_box_metrics.descent - intrinsic_metrics.descent;
    }
    container_builder_.SetTrimBlockEndBy(block_end_to_be_trimmed);
  }
}

void InlineLayoutAlgorithm::PlaceBlockInInline(const InlineItem& item,
                                               InlineItemResult* item_result,
                                               LogicalLineItems* line_box) {
  DCHECK_EQ(item.Type(), InlineItem::kBlockInInline);
  LayoutObject* layout_object = item.GetLayoutObject();
  DCHECK(layout_object);
  DCHECK(layout_object->IsAnonymous());
  DCHECK(!layout_object->IsInline());
  DCHECK(item_result->layout_result);
  const LayoutResult& result = *item_result->layout_result;
  const auto& box_fragment =
      To<PhysicalBoxFragment>(result.GetPhysicalFragment());
  LogicalBoxFragment fragment(GetConstraintSpace().GetWritingDirection(),
                              box_fragment);

  // Setup |container_builder_|. Set it up here instead of in |CreateLine|,
  // because there should be only one block-in-inline, and we need data only
  // from the block-in-inline, not from other |InlineItem|s.
  container_builder_.SetIsBlockInInline();
  container_builder_.SetInlineSize(fragment.InlineSize());

  if (!result.IsSelfCollapsing()) {
    // Block-in-inline is wrapped in an anonymous block that has no margins.
    const FontHeight metrics = fragment.BaselineMetrics(
        /*margins=*/LineBoxStrut(), baseline_type_);
    box_states_->OnBlockInInline(metrics, line_box);
  }

  end_margin_strut_ = result.EndMarginStrut();
  container_builder_.SetExclusionSpace(result.GetExclusionSpace());
  container_builder_.SetAdjoiningObjectTypes(result.GetAdjoiningObjectTypes());
  lines_until_clamp_ = result.LinesUntilClamp();
  if (box_fragment.MayHaveDescendantAboveBlockStart()) [[unlikely]] {
    container_builder_.SetMayHaveDescendantAboveBlockStart(true);
  }

  line_box->AddChild(item_result->layout_result.Get(),
                     /*offset=*/LogicalOffset(), item_result->inline_size,
                     /*children_count=*/0, item.BidiLevel());
  item_result->layout_result = nullptr;
}

// Place all out-of-flow objects in |line_box_|.
void InlineLayoutAlgorithm::PlaceOutOfFlowObjects(
    const LineInfo& line_info,
    const FontHeight& line_box_metrics,
    LogicalLineItems* line_box) {
  DCHECK(line_info.IsEmptyLine() || !line_box_metrics.IsEmpty())
      << "Non-empty lines must have a valid set of linebox metrics.";

  // All children within the linebox are positioned relative to the baseline,
  // then shifted later using LineBoxFragmentBuilder::MoveInBlockDirection.
  const FontHeight metrics =
      line_info.IsEmptyLine() ? FontHeight() : line_box_metrics;

  // The location of the "next" line.
  //
  // This uses ConstraintSpace::Direction rather than
  // LineInfo::BaseDirection as this is for a block-level object rather than
  // an inline-level object.
  //
  // Similarly this uses the available size to determine which edge to align
  // to, and *does not* avoid floats.
  const LayoutUnit block_level_line_location =
      IsLtr(GetConstraintSpace().Direction())
          ? LayoutUnit()
          : GetConstraintSpace().AvailableSize().inline_size;

  // This offset represents the position of the "next" line, relative to the
  // line we are currently creating, (this takes into account text-indent, etc).
  const LayoutUnit block_level_inline_offset =
      block_level_line_location -
      (container_builder_.BfcLineOffset() -
       GetConstraintSpace().GetBfcOffset().line_offset);

  // To correctly determine which "line" block-level out-of-flow positioned
  // object is placed on, we need to keep track of if there is any inline-level
  // content preceeding it.
  bool has_preceding_inline_level_content = false;
  bool has_rtl_block_level_out_of_flow_objects = false;
  const bool is_ltr = IsLtr(line_info.BaseDirection());

  for (LogicalLineItem& child : *line_box) {
    has_preceding_inline_level_content |=
        child.HasInFlowFragment() || child.has_non_empty_inline_box_start;

    const LayoutObject* box = child.out_of_flow_positioned_box;
    if (!box) {
      continue;
    }

    LogicalOffset static_offset(LayoutUnit(), -metrics.ascent);
    if (box->Style().IsOriginalDisplayInlineType()) {
      // An inline-level OOF element positions itself within the line, at the
      // position it would have been if it was in-flow.
      static_offset.inline_offset = child.rect.offset.inline_offset;

      // The static-position of inline-level OOF-positioned nodes depends on
      // previous floats (if any).
      //
      // If we are an empty-inline we may not have the correct BFC block-offset
      // yet. Due to this we need to mark this node as having adjoining
      // objects, and perform a re-layout if our position shifts.
      container_builder_.AddAdjoiningObjectTypes(kAdjoiningInlineOutOfFlow);
    } else {
      // A block-level OOF element positions itself on the "next" line. However
      // only shifts down if there is preceding inline-level content.
      static_offset.inline_offset = block_level_inline_offset;
      if (is_ltr) {
        if (has_preceding_inline_level_content) {
          static_offset.block_offset += metrics.LineHeight();
        }
      } else {
        // "Preceding" is in logical order, but this loop is in visual order. In
        // RTL, move objects down in the reverse-order loop below.
        has_rtl_block_level_out_of_flow_objects = true;
      }
    }

    child.rect.offset = static_offset;
  }

  if (has_rtl_block_level_out_of_flow_objects) [[unlikely]] {
    has_preceding_inline_level_content = false;
    for (uint32_t i = line_box->size(); i > 0; --i) {
      LogicalLineItem& child = (*line_box)[i - 1];
      const LayoutObject* box = child.out_of_flow_positioned_box;
      if (!box) {
        has_preceding_inline_level_content |=
            child.HasInFlowFragment() || child.has_non_empty_inline_box_start;
        continue;
      }
      if (has_preceding_inline_level_content &&
          !box->Style().IsOriginalDisplayInlineType()) {
        child.rect.offset.block_offset += metrics.LineHeight();
      }
    }
  }
}

void InlineLayoutAlgorithm::PlaceFloatingObjects(
    const FontHeight& line_box_metrics,
    const LineLayoutOpportunity& opportunity,
    LayoutUnit ruby_block_start_adjust,
    LineInfo* line_info,
    LogicalLineItems* line_box) {
  DCHECK(line_info->IsEmptyLine() || !line_box_metrics.IsEmpty())
      << "Non-empty lines must have a valid set of linebox metrics.";

  // All children within the linebox are positioned relative to the baseline,
  // then shifted later using LineBoxFragmentBuilder::MoveInBlockDirection.
  const FontHeight metrics =
      line_info->IsEmptyLine() ? FontHeight() : line_box_metrics;

  // Any unpositioned floats we encounter need to be placed on the "next" line.
  // This BFC block-offset represents the start of the "next" line.
  const LayoutUnit origin_bfc_block_offset =
      opportunity.bfc_block_offset + metrics.LineHeight();

  const LayoutUnit bfc_line_offset = container_builder_.BfcLineOffset();
  const LayoutUnit bfc_block_offset =
      line_info->IsEmptyLine()
          ? GetConstraintSpace().ExpectedBfcBlockOffset()
          : line_info->GetBfcOffset().block_offset + ruby_block_start_adjust;

  for (LogicalLineItem& child : *line_box) {
    // We need to position any floats which should be on the "next" line now.
    // If this is an empty inline, all floats are positioned during the
    // PositionLeadingFloats step.
    if (child.unpositioned_float) {
      // If we're resuming in a parallel fragmentation flow, the line breaker
      // should not leave any unpositioned floats behind.
      DCHECK(!GetBreakToken() || !GetBreakToken()->IsInParallelBlockFlow());

      PositionedFloat positioned_float =
          PositionFloat(origin_bfc_block_offset, child.unpositioned_float.Get(),
                        &GetExclusionSpace());
      const BlockBreakToken* break_token = positioned_float.BreakToken();
      if (break_token) {
        const auto* parallel_token =
            InlineBreakToken::CreateForParallelBlockFlow(
                node_, child.item_index, *break_token);
        line_info->PropagateParallelFlowBreakToken(parallel_token);
        if (positioned_float.minimum_space_shortage) {
          line_info->PropagateMinimumSpaceShortage(
              positioned_float.minimum_space_shortage);
          DCHECK_EQ(positioned_float.tallest_unbreakable_block_size,
                    LayoutUnit());
        } else if (positioned_float.tallest_unbreakable_block_size) {
          line_info->PropagateTallestUnbreakableBlockSize(
              positioned_float.tallest_unbreakable_block_size);
        }
      }
      if (!break_token || !break_token->IsBreakBefore()) {
        child.layout_result = positioned_float.layout_result;
        child.bfc_offset = positioned_float.bfc_offset;
        child.unpositioned_float = nullptr;
      }
    }

    // Skip any children which aren't positioned floats.
    if (!child.layout_result ||
        !child.layout_result->GetPhysicalFragment().IsFloating()) {
      continue;
    }

    LayoutUnit block_offset;
    if (IsFlippedLinesWritingMode(GetConstraintSpace().GetWritingMode())) {
      const LogicalFragment fragment(
          GetConstraintSpace().GetWritingDirection(),
          child.layout_result->GetPhysicalFragment());
      block_offset = -fragment.BlockSize() - child.bfc_offset.block_offset +
                     bfc_block_offset + metrics.descent;
    } else {
      block_offset =
          child.bfc_offset.block_offset - bfc_block_offset - metrics.ascent;
    }

    // We need to manually account for the flipped-lines writing mode here :(.
    child.rect.offset = {child.bfc_offset.line_offset - bfc_line_offset,
                         block_offset};
  }
}

// Apply `text-align` property to the line.
// Returns the aligned offset.
LayoutUnit InlineLayoutAlgorithm::ApplyTextAlign(LineInfo* line_info) {
  // LineInfo::WidthForAlignment may return a negative value, as text-indent
  // can accept negative values. We need to use this un-clamped value for
  // alignment, instead of just LineInfo::Width.
  const LayoutUnit space =
      line_info->AvailableWidth() - line_info->WidthForAlignment();

  ETextAlign text_align = line_info->TextAlign();
  if (text_align == ETextAlign::kJustify) {
    // The bases and texts of ruby go through ApplyRubyAlign() instead.
    DCHECK(!line_info->IsRubyBase());
    DCHECK(!line_info->IsRubyText());
    const std::optional<LayoutUnit> offset =
        ApplyJustification(space,
                           Node().IsSvgText() ? JustificationTarget::kSvgText
                                              : JustificationTarget::kNormal,
                           line_info);
    if (offset) {
      return *offset;
    }

    // If justification fails, fallback to 'text-align: start'.
    text_align = ETextAlign::kStart;
  }

  return LineOffsetForTextAlign(text_align, line_info->BaseDirection(), space);
}

LayoutUnit InlineLayoutAlgorithm::SetAnnotationOverflow(
    const LineInfo& line_info,
    const LogicalLineItems& line_box,
    const FontHeight& line_box_metrics,
    std::optional<FontHeight> annotation_font_height) {
  const ComputedStyle& line_style = line_info.LineStyle();
  AnnotationMetrics annotation_metrics = ComputeAnnotationOverflow(
      line_box, line_box_metrics, LayoutUnit(line_style.ComputedFontSize()),
      annotation_font_height);
  if (IsFlippedLinesWritingMode(line_style.GetWritingMode())) {
    std::swap(annotation_metrics.overflow_over,
              annotation_metrics.overflow_under);
    std::swap(annotation_metrics.space_over, annotation_metrics.space_under);
  }
  const LayoutUnit annotation_overflow_block_start =
      annotation_metrics.overflow_over;
  const LayoutUnit annotation_overflow_block_end =
      annotation_metrics.overflow_under;
  const LayoutUnit annotation_space_block_start = annotation_metrics.space_over;
  const LayoutUnit annotation_space_block_end = annotation_metrics.space_under;
  const LayoutUnit block_start_annotation_space =
      GetConstraintSpace().BlockStartAnnotationSpace();

  LayoutUnit block_offset_shift = annotation_overflow_block_start;
  // If the previous line has block-end annotation overflow and this line has
  // block-start annotation space, shift up the block offset of this line.
  if (block_start_annotation_space < LayoutUnit() &&
      annotation_space_block_start) {
    const LayoutUnit overflow = -block_start_annotation_space;
    block_offset_shift = -std::min(annotation_space_block_start, overflow);
  }

  // If this line has block-start annotation overflow and the previous line
  // has block-end annotation space, borrow the block-end space of the
  // previous line and shift down the block offset by |overflow - space|.
  if (annotation_overflow_block_start &&
      block_start_annotation_space > LayoutUnit()) {
    block_offset_shift =
        (annotation_overflow_block_start - block_start_annotation_space)
            .ClampNegativeToZero();
  }

  if (annotation_overflow_block_end) {
    container_builder_.SetAnnotationOverflow(annotation_overflow_block_end);
  } else if (annotation_space_block_end) {
    container_builder_.SetBlockEndAnnotationSpace(annotation_space_block_end);
  }

  return block_offset_shift;
}

bool InlineLayoutAlgorithm::AddAnyClearanceAfterLine(
    const LineInfo& line_info) {
  const InlineItemResults& line_items = line_info.Results();
  if (line_items.empty()) {
    return true;
  }

  // If the last item was a <br> we need to adjust the content_size to clear
  // floats if specified. The <br> element must be at the back of the item
  // result list as it forces a line to break.
  const InlineItemResult& item_result = line_items.back();
  DCHECK(item_result.item);
  const InlineItem& item = *item_result.item;
  const LayoutObject* layout_object = item.GetLayoutObject();
  const LayoutUnit content_size = container_builder_.LineHeight();

  // layout_object may be null in certain cases, e.g. if it's a kBidiControl.
  if (layout_object && layout_object->IsBR()) {
    const LayoutUnit line_box_bfc_block_offset =
        *container_builder_.LineBoxBfcBlockOffset();
    BfcOffset bfc_offset = {LayoutUnit(),
                            line_box_bfc_block_offset + content_size};
    const LayoutUnit block_end_offset_without_clearence =
        bfc_offset.block_offset;
    const EClear clear_type = item.Style().Clear(Style().Direction());
    if (clear_type != EClear::kNone) {
      AdjustToClearance(GetExclusionSpace().ClearanceOffset(clear_type),
                        &bfc_offset);

      // Unlike regular CSS clearance (which adds space *before* content), BR
      // clearance is about adding space *after* content. Store the amount of
      // space to add, so that we push subsequent content (and stretch the
      // container) past the relevant floats.
      container_builder_.SetClearanceAfterLine(
          bfc_offset.block_offset - block_end_offset_without_clearence);
    }

    if (GetConstraintSpace().HasBlockFragmentation() &&
        GetExclusionSpace().NeedsClearancePastFragmentainer(clear_type)) {
      return false;
    }
  }
  return true;
}

const LayoutResult* InlineLayoutAlgorithm::Layout() {
  const ConstraintSpace& constraint_space = GetConstraintSpace();
  ExclusionSpace initial_exclusion_space;
  initial_exclusion_space.CopyFrom(constraint_space.GetExclusionSpace());

  // Clear break tokens (for fragmented floats) propagated from the previous
  // line (or even the *current* line, in cases where we retry layout after
  // having resolved the BFC offset).
  context_->ClearParallelFlowBreakTokens();

  end_margin_strut_ = constraint_space.GetMarginStrut();
  container_builder_.SetAdjoiningObjectTypes(
      constraint_space.GetAdjoiningObjectTypes());
  lines_until_clamp_ = constraint_space.LinesUntilClamp();

  // In order to get the correct list of layout opportunities, we need to
  // position any "leading" floats within the exclusion space first.
  LeadingFloats leading_floats;
  PositionLeadingFloats(initial_exclusion_space, leading_floats);

  // Determine our BFC block-offset, but *don't* set it on the builder yet as
  // we might be an empty line.
  bool is_pushed_by_floats = false;
  LayoutUnit bfc_block_offset =
      constraint_space.ForcedBfcBlockOffset().value_or(
          constraint_space.GetBfcOffset().block_offset +
          constraint_space.GetMarginStrut().Sum());

  // Also apply clearance if necessary.
  if (constraint_space.HasClearanceOffset() &&
      bfc_block_offset < constraint_space.ClearanceOffset()) {
    bfc_block_offset = constraint_space.ClearanceOffset();
    is_pushed_by_floats = true;
  }

  // We query all the layout opportunities on the initial exclusion space up
  // front, as if the line breaker may add floats and change the opportunities.
  const LayoutOpportunityVector opportunities =
      initial_exclusion_space.AllLayoutOpportunities(
          {constraint_space.GetBfcOffset().line_offset, bfc_block_offset},
          constraint_space.AvailableSize().inline_size,
          constraint_space.Direction());

  const InlineBreakToken* break_token = GetBreakToken();

  if (break_token && break_token->IsInParallelBlockFlow()) {
    container_builder_.SetIsLineForParallelFlow();
  }

  FragmentItemsBuilder* const items_builder = context_->ItemsBuilder();
  DCHECK(items_builder);
  LogicalLineContainer* const line_container =
      items_builder->AcquireLogicalLineContainer();
  DCHECK(line_container);
  // Determine which line breaker to use.
  LineBreakStrategy line_break_strategy(context_, Node(), Style(), break_token,
                                        column_spanner_path_);
  bool is_line_created = false;
  bool is_end_paragraph = false;
  LayoutUnit line_block_size;
  LayoutUnit block_delta;
  uint32_t opportunities_index = 0;
  while (opportunities_index < opportunities.size()) {
    const LayoutOpportunity& opportunity = opportunities[opportunities_index];

#if DCHECK_IS_ON()
    // Make sure the last opportunity has the correct properties.
    if ((opportunities_index + 1) == opportunities.size()) {
      // We shouldn't have any shapes affecting the last opportunity.
      DCHECK(!opportunity.HasShapeExclusions());
      DCHECK_EQ(line_block_size, LayoutUnit());
      DCHECK_EQ(block_delta, LayoutUnit());

      // The opportunity should match the given available size, (however need
      // to check if the inline-size got saturated first).
      if (opportunity.rect.InlineSize() != LayoutUnit::Max()) {
        DCHECK_EQ(opportunity.rect.InlineSize(),
                  constraint_space.AvailableSize().inline_size);
      }
      DCHECK_EQ(opportunity.rect.BlockSize(), LayoutUnit::Max());
    }
#endif

    // Reset any state that may have been modified in a previous pass.
    container_builder_.Reset();
    container_builder_.SetExclusionSpace(initial_exclusion_space);
    is_line_created = false;

    const LineLayoutOpportunity line_opportunity =
        opportunity.ComputeLineLayoutOpportunity(constraint_space,
                                                 line_block_size, block_delta);
    if (line_break_strategy.NeedsToPrepare()) [[unlikely]] {
      line_break_strategy.Prepare(
          context_, Node(), constraint_space,
          base::span(opportunities).subspan(opportunities_index),
          line_opportunity, leading_floats, break_token, &GetExclusionSpace());
    }
    bool is_line_info_cached = false;
    LineInfo& line_info =
        context_->GetLineInfo(break_token, is_line_info_cached);
    if (is_line_info_cached) [[unlikely]] {
      // Update the BFC offset because it was not known when the `line_info` was
      // cached.
      line_info.SetBfcOffset({line_opportunity.line_left_offset,
                              line_opportunity.bfc_block_offset});
    } else {
      LineBreaker line_breaker(Node(), LineBreakerMode::kContent,
                               constraint_space, line_opportunity,
                               leading_floats, break_token,
                               column_spanner_path_, &GetExclusionSpace());
      line_break_strategy.SetupLineBreaker(context_, line_breaker);
      line_breaker.NextLine(&line_info);
    }

    if (const LayoutResult* block_in_inline_result =
            line_info.BlockInInlineLayoutResult()) {
      if (block_in_inline_result->Status() != LayoutResult::kSuccess)
          [[unlikely]] {
        return block_in_inline_result;
      }

      if (block_in_inline_result->IsPushedByFloats()) {
        container_builder_.SetIsPushedByFloats();
      } else if (block_in_inline_result->SubtreeModifiedMarginStrut()) {
        container_builder_.SetSubtreeModifiedMarginStrut();
      }
    }

    // Set our BFC block-offset if we aren't an empty line.
    if (!line_info.IsEmptyLine()) {
      const LayoutResult* block_in_inline_result =
          line_info.BlockInInlineLayoutResult();
      if (block_in_inline_result && block_in_inline_result->BfcBlockOffset()) {
        const LayoutUnit result_bfc_block_offset =
            *block_in_inline_result->BfcBlockOffset();
        container_builder_.SetBfcBlockOffset(result_bfc_block_offset);
        container_builder_.SetLineBoxBfcBlockOffset(result_bfc_block_offset);
      } else {
        container_builder_.SetBfcBlockOffset(bfc_block_offset);
        container_builder_.SetLineBoxBfcBlockOffset(
            line_info.GetBfcOffset().block_offset);
        if (is_pushed_by_floats) {
          container_builder_.SetIsPushedByFloats();
        }
      }

      // Abort if something before needs to know the correct BFC block-offset.
      if (container_builder_.GetAdjoiningObjectTypes() &&
          bfc_block_offset != constraint_space.ExpectedBfcBlockOffset()) {
        return container_builder_.Abort(LayoutResult::kBfcBlockOffsetResolved);
      }
    }

    // If this fragment will be larger than the inline-size of the opportunity,
    // *and* the opportunity is smaller than the available inline-size, and the
    // container autowraps, continue to the next opportunity.
    if (line_info.HasOverflow() &&
        line_opportunity.AvailableFloatInlineSize() !=
            constraint_space.AvailableSize().inline_size &&
        Node().Style().ShouldWrapLine()) {
      DCHECK(!line_info.IsBlockInInline());

      // Shapes are *special*. We need to potentially increment the block-delta
      // by 1px each loop to properly test each potential position of the line.
      if (opportunity.HasShapeExclusions() &&
          block_delta < opportunity.rect.BlockSize() &&
          !opportunity.IsBlockDeltaBelowShapes(block_delta)) [[unlikely]] {
        block_delta += LayoutUnit(1);
        line_block_size = LayoutUnit();
        continue;
      }
      // We've either don't have any shapes, or run out of block-delta space
      // to test, proceed to the next layout opportunity.
      if ((opportunities_index + 1) != opportunities.size()) {
        block_delta = LayoutUnit();
        line_block_size = LayoutUnit();
        ++opportunities_index;
        continue;
      }
      // Normally the last opportunity should fit the line, but arithmetic
      // overflow can lead to failures for all opportunities. Just let the line
      // to overflow in that case.
    }

    PrepareBoxStates(line_info, break_token);

    CreateLine(line_opportunity, &line_info, line_container);
    is_line_created = true;
    is_end_paragraph = line_info.IsEndParagraph();

    // Adjust the line BFC block-offset if we have a ruby annotation. Blink also
    // does so for an initial letter, which no line has yet.
    const LayoutUnit block_start_adjust =
        line_info.AnnotationBlockStartAdjustment();
    if (block_start_adjust) [[unlikely]] {
      DCHECK(container_builder_.BfcBlockOffset());
      DCHECK(container_builder_.LineBoxBfcBlockOffset());
      DCHECK(!line_info.IsEmptyLine());
      container_builder_.SetLineBoxBfcBlockOffset(
          line_info.GetBfcOffset().block_offset + block_start_adjust);
      container_builder_.SetAnnotationBlockOffsetAdjustment(block_start_adjust);
    }

    // We now can check the block-size of the fragment, and it fits within the
    // opportunity. Also include the ruby annotations so that they don't
    // intersect with any floats.
    const LayoutUnit total_block_size =
        container_builder_.LineHeight() + block_start_adjust +
        container_builder_.AnnotationOverflow().ClampNegativeToZero();

    // Now that we have the block-size of the line, we can re-test the layout
    // opportunity to see if we fit into the (potentially) non-rectangular
    // shape area.
    if (opportunity.HasShapeExclusions() && !line_info.IsEmptyLine())
        [[unlikely]] {
      const LayoutUnit new_inline_size =
          opportunity
              .ComputeLineLayoutOpportunity(constraint_space, total_block_size,
                                            block_delta)
              .AvailableInlineSize();
      if (new_inline_size < line_opportunity.AvailableInlineSize() &&
          line_block_size != total_block_size) {
        line_block_size = total_block_size;
        continue;
      }
    }

    // Check if the line will fit in the current opportunity.
    if (total_block_size + block_delta > opportunity.rect.BlockSize()) {
      block_delta = LayoutUnit();
      line_block_size = LayoutUnit();
      ++opportunities_index;
      continue;
    }

    // Success!
    container_builder_.SetBreakToken(line_info.GetBreakToken());
    container_builder_.SetBaseDirection(line_info.BaseDirection());

    // Propagate any break tokens for floats that we fragmented before or inside
    // to the block container in 3 steps: 1) in `PositionLeadingFloats`, 2) from
    // `LineInfo` here, 3) then `CreateLine` may propagate more.
    for (const auto& parallel_token : line_info.ParallelFlowBreakTokens()) {
      DCHECK(parallel_token->IsInParallelBlockFlow());
      context_->PropagateParallelFlowBreakToken(parallel_token.Get());
    }
    if (std::optional<LayoutUnit> minimum_space_shortage =
            line_info.MinimumSpaceShortage()) {
      container_builder_.PropagateSpaceShortage(minimum_space_shortage);
      DCHECK(!line_info.TallestUnbreakableBlockSize());
    } else if (LayoutUnit tallest_unbreakable_block_size =
                   line_info.TallestUnbreakableBlockSize()) {
      container_builder_.PropagateTallestUnbreakableBlockSize(
          tallest_unbreakable_block_size);
    }

    if (line_info.IsEmptyLine()) {
      DCHECK_EQ(container_builder_.BlockSize(), LayoutUnit());
      DCHECK(!container_builder_.BfcBlockOffset());

      container_builder_.SetIsSelfCollapsing();
      container_builder_.SetIsEmptyLineBox();

      // Finally respect the forced BFC block-offset if present.
      if (std::optional<LayoutUnit> forced_bfc_block_offset =
              constraint_space.ForcedBfcBlockOffset()) {
        container_builder_.SetBfcBlockOffset(*forced_bfc_block_offset);
        container_builder_.SetLineBoxBfcBlockOffset(*forced_bfc_block_offset);
      }
    } else {
      if (!AddAnyClearanceAfterLine(line_info)) {
        return container_builder_.Abort(LayoutResult::kOutOfFragmentainerSpace);
      }
      container_builder_.SetBlockSize(container_builder_.LineHeight());

      // Margins should only collapse across "certain zero-height line boxes".
      // https://drafts.csswg.org/css2/box.html#collapsing-margins
      if (!line_info.IsBlockInInline()) {
        end_margin_strut_ = MarginStrut();
        if (lines_until_clamp_) {
          *lines_until_clamp_ = *lines_until_clamp_ - 1;
        }
      }

      // As we aren't an empty inline we should have correctly placed all
      // our adjoining objects, and shouldn't propagate this information
      // to siblings.
      container_builder_.ResetAdjoiningObjectTypes();
    }
    break;
  }

  CHECK(is_line_created);
  container_builder_.SetEndMarginStrut(end_margin_strut_);
  if (lines_until_clamp_) {
    container_builder_.SetLinesUntilClamp(lines_until_clamp_);
  }

  DCHECK(items_builder);
  container_builder_.PropagateChildrenData(*line_container);
  const LayoutResult* layout_result = container_builder_.ToLineBoxFragment();
  items_builder->AssociateLogicalLineContainer(
      line_container, layout_result->GetPhysicalFragment());
  line_break_strategy.DidCreateLine(is_end_paragraph);
  return layout_result;
}

// This positions any "leading" floats within the given exclusion space.
// If we are also an empty inline, it will add any out-of-flow descendants.
void InlineLayoutAlgorithm::PositionLeadingFloats(
    ExclusionSpace& exclusion_space,
    LeadingFloats& leading_floats) {
  if (GetBreakToken() && GetBreakToken()->IsInParallelBlockFlow()) {
    // Bail, and let the line breaker deal with any kind of parallel flow.
    return;
  }

  const InlineItems& items = Node().ItemsData(/*is_first_line=*/false).items;

  uint32_t index = GetBreakToken() ? GetBreakToken()->StartItemIndex() : 0;
  for (; index < items.size(); ++index) {
    const InlineItem& item = *items[index];

    // Abort if we've found something non-empty.
    if (!item.IsEmptyItem()) {
      break;
    }

    if (item.Type() != InlineItem::kFloating) {
      continue;
    }

    container_builder_.AddAdjoiningObjectTypes(
        item.GetLayoutObject()->Style().Floating(
            GetConstraintSpace().Direction()) == EFloat::kLeft
            ? kAdjoiningFloatLeft
            : kAdjoiningFloatRight);

    // If we are an empty inline, and don't have the special empty-inline
    // exclusion space, we can just use the initial exclusion space.
    const LayoutUnit origin_bfc_block_offset =
        GetConstraintSpace().ExpectedBfcBlockOffset();

    const PositionedFloat positioned_float = PositionFloat(
        origin_bfc_block_offset, item.GetLayoutObject(), &exclusion_space);

    const InlineBreakToken* parallel_break_token = nullptr;
    if (GetConstraintSpace().HasBlockFragmentation()) {
      // Propagate any breaks before or inside floats to the block container.
      if (const auto* float_break_token = positioned_float.BreakToken()) {
        parallel_break_token = InlineBreakToken::CreateForParallelBlockFlow(
            node_, {index, item.StartOffset()}, *float_break_token);
      }
    }

    leading_floats.Add(positioned_float, parallel_break_token);
  }
  leading_floats.SetHandledIndex(index);
}

PositionedFloat InlineLayoutAlgorithm::PositionFloat(
    LayoutUnit origin_bfc_block_offset,
    LayoutObject* floating_object,
    ExclusionSpace* exclusion_space) {
  const ConstraintSpace& space = GetConstraintSpace();
  const BfcOffset origin_bfc_offset = {space.GetBfcOffset().line_offset,
                                       origin_bfc_block_offset};

  const BlockNode child(To<LayoutBox>(floating_object));
  UnpositionedFloat unpositioned_float(
      child, /* break_token */ nullptr, space.AvailableSize(),
      child.IsReplaced() ? space.ReplacedChildPercentageResolutionSize()
                         : space.PercentageResolutionSize(),
      origin_bfc_offset, space, Style(), space.FragmentainerBlockSize(),
      space.FragmentainerOffset());
  const PositionedFloat positioned_float =
      ::mitto::PositionFloat(&unpositioned_float, exclusion_space);

  if (positioned_float.minimum_space_shortage) {
    container_builder_.PropagateSpaceShortage(
        positioned_float.minimum_space_shortage);
    DCHECK_EQ(positioned_float.tallest_unbreakable_block_size, LayoutUnit());
  } else if (positioned_float.tallest_unbreakable_block_size) {
    container_builder_.PropagateTallestUnbreakableBlockSize(
        positioned_float.tallest_unbreakable_block_size);
  }

  return positioned_float;
}

}  // namespace mitto
