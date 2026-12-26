// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the builders of box and line fragments share: the size, the children,
// the positioned boxes on their way to their containing block, and what layout
// hands back beside the fragment.
//
// Upstream: third_party/blink/renderer/core/layout/fragment_builder.h
// Upstream: third_party/blink/renderer/core/layout/fragment_builder.cc

#ifndef MITTO_LAYOUT_FRAGMENT_BUILDER_H_
#define MITTO_LAYOUT_FRAGMENT_BUILDER_H_

#include <stddef.h>

#include <optional>

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_appeal.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/margin_strut.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/list/unpositioned_list_marker.h"
#include "mitto/layout/logical_fragment_link.h"
#include "mitto/layout/oof_positioned_node.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/style_variant.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class AnchorMap;
class EarlyBreak;
class InlineBreakToken;

class FragmentBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  using ChildrenVector = LogicalFragmentLinkVector;

  FragmentBuilder(const FragmentBuilder&) = delete;
  FragmentBuilder& operator=(const FragmentBuilder&) = delete;

  const ComputedStyle& Style() const { return *style_; }
  void SetStyleVariant(StyleVariant style_variant) {
    style_variant_ = style_variant;
  }

  const ConstraintSpace& GetConstraintSpace() const { return space_; }

  WritingDirectionMode GetWritingDirection() const {
    return writing_direction_;
  }
  WritingMode GetWritingMode() const {
    return writing_direction_.GetWritingMode();
  }
  TextDirection Direction() const { return writing_direction_.Direction(); }

  // Return true if this is the fragment of the root of the box tree.
  bool IsRoot() const;

  const BreakToken* PreviousBreakToken() const { return previous_break_token_; }

  void SetIsNewFormattingContext(bool is_new_fc) { is_new_fc_ = is_new_fc; }

  // Either this function or SetBoxType must be called before ToBoxFragment().
  PhysicalFragment::BoxType GetBoxType() const;
  // Override the box type, when |LayoutObject| does not say it, as for a
  // fragmentainer.
  void SetBoxType(PhysicalFragment::BoxType box_type) { box_type_ = box_type; }
  bool IsFragmentainerBoxType() const {
    return PhysicalFragment::IsFragmentainerBoxType(GetBoxType());
  }

  LayoutUnit InlineSize() const { return size_.inline_size; }
  LayoutUnit BlockSize() const {
    DCHECK(HasBlockSize());
    return size_.block_size;
  }
  const LogicalSize& Size() const {
    DCHECK(HasBlockSize());
    return size_;
  }
  void SetBlockSize(LayoutUnit block_size) { size_.block_size = block_size; }
  bool HasBlockSize() const { return size_.block_size != kIndefiniteSize; }

  // Return true if the size of the fragment will not change any more, so that
  // what depends on it, such as a positioned box, can be laid out.
  bool HasFinalSize() const { return has_final_size_; }

  const LayoutObject* GetLayoutObject() const { return layout_object_; }

  LayoutUnit BfcLineOffset() const { return bfc_line_offset_; }
  void SetBfcLineOffset(LayoutUnit bfc_line_offset) {
    bfc_line_offset_ = bfc_line_offset;
  }

  // The BFC block-offset is where this fragment was positioned within the BFC.
  // If it is not set, this fragment may be placed anywhere within the BFC.
  const std::optional<LayoutUnit>& BfcBlockOffset() const {
    return bfc_block_offset_;
  }
  void SetBfcBlockOffset(LayoutUnit bfc_block_offset) {
    bfc_block_offset_ = bfc_block_offset;
  }
  void ResetBfcBlockOffset() { bfc_block_offset_.reset(); }

  void SetEndMarginStrut(const MarginStrut& end_margin_strut) {
    end_margin_strut_ = end_margin_strut;
  }

  void SetMayHaveDescendantAboveBlockStart(bool b) {
#if DCHECK_IS_ON()
    is_may_have_descendant_above_block_start_explicitly_set_ = true;
#endif
    may_have_descendant_above_block_start_ = b;
  }

  ExclusionSpace& GetExclusionSpace() { return exclusion_space_; }
  void SetExclusionSpace(const ExclusionSpace& exclusion_space) {
    exclusion_space_ = exclusion_space;
  }

  // The outside marker of a list item, while it waits for a place.
  const UnpositionedListMarker& GetUnpositionedListMarker() const {
    return unpositioned_list_marker_;
  }
  void SetUnpositionedListMarker(const UnpositionedListMarker& marker) {
    DCHECK(!unpositioned_list_marker_ || !marker);
    unpositioned_list_marker_ = marker;
  }
  void ClearUnpositionedListMarker() {
    unpositioned_list_marker_ = UnpositionedListMarker();
  }

  // See |ConstraintSpace::LinesUntilClamp()|.
  void SetLinesUntilClamp(const std::optional<int>& value) {
    lines_until_clamp_ = value;
  }

  // The anchors in the fragment so far, or null for none.
  const AnchorMap* GetAnchorMap() const { return anchor_map_; }

  void ReplaceChild(size_t index,
                    const PhysicalFragment& new_child,
                    LogicalOffset offset);

  const ChildrenVector& Children() const { return children_; }

  // Builder has non-trivial out-of-flow descendant methods.
  // These methods are building blocks for implementation of
  // out-of-flow descendants by layout algorithms.
  //
  // They are intended to be used by layout algorithm like this:
  //
  // Part 1: layout algorithm positions in-flow children.
  //   out-of-flow children, and out-of-flow descendants of fragments
  //   are stored inside builder.
  //
  // for (child : children)
  //   if (child->position == (Absolute or Fixed))
  //     builder->AddOutOfFlowChildCandidate(child);
  //   else
  //     fragment = child->Layout()
  //     builder->AddChild(fragment)
  // end
  //
  // builder->SetSize
  //
  // Part 2: the positioned boxes whose containing block this is are laid out.
  //
  // builder->HandleOofsAndSpecialDescendants();
  void AddOutOfFlowChildCandidate(const BlockNode& child,
                                  const LogicalStaticPosition& static_position,
                                  bool allow_top_layer_nodes = false);
  // A positioned box in an inline formatting context, whose static position is
  // `child_offset` in the line or in the inline box.
  void AddOutOfFlowInlineChildCandidate(
      BlockNode child,
      const LogicalOffset& child_offset,
      WritingDirectionMode inline_container_writing_direction,
      LayoutUnit line_box_block_size);
  void AddOutOfFlowDescendant(const LogicalOofPositionedNode& descendant);

  // Hands over the candidates, and forgets them.
  HeapValueVector<LogicalOofPositionedNode> TakeOutOfFlowPositionedCandidates();

  bool HasOutOfFlowPositionedCandidates() const {
    return !oof_positioned_candidates_.empty();
  }
  bool HasOutOfFlowPositionedDescendants() const {
    return !oof_positioned_descendants_.empty();
  }

  // This method should only be used within the inline layout algorithm. It is
  // used to convey all OOF candidates to the enclosing block.
  //
  // During the inline layout algorithm, we don't have enough information to lay
  // out OOF candidates yet, as a containing box may be split over multiple
  // lines, instead we bubble all the descendants up to the parent block layout
  // algorithm, to perform the final OOF layout and positioning.
  void MoveOutOfFlowDescendantCandidatesToDescendants();

  void SetIsSelfCollapsing() { is_self_collapsing_ = true; }

  void SetIsPushedByFloats() { is_pushed_by_floats_ = true; }
  bool IsPushedByFloats() const { return is_pushed_by_floats_; }

  // Set when subtree has modified the incoming margin-strut, such that it may
  // change our final position.
  void SetSubtreeModifiedMarginStrut() {
    DCHECK(!BfcBlockOffset());
    subtree_modified_margin_strut_ = true;
  }

  void ResetAdjoiningObjectTypes() {
    adjoining_object_types_ = kAdjoiningNone;
    has_adjoining_object_descendants_ = false;
  }
  void AddAdjoiningObjectTypes(AdjoiningObjectTypes adjoining_object_types) {
    adjoining_object_types_ |= adjoining_object_types;
    has_adjoining_object_descendants_ |= adjoining_object_types != 0;
  }

  // See LayoutResult::BlockEndAnnotationSpace().
  void SetBlockEndAnnotationSpace(LayoutUnit space) {
    block_end_annotation_space_ = space;
  }

  void SetAdjoiningObjectTypes(AdjoiningObjectTypes adjoining_object_types) {
    adjoining_object_types_ = adjoining_object_types;
  }
  void SetHasAdjoiningObjectDescendants(bool has_adjoining_object_descendants) {
    has_adjoining_object_descendants_ = has_adjoining_object_descendants;
  }
  AdjoiningObjectTypes GetAdjoiningObjectTypes() const {
    return adjoining_object_types_;
  }

  void SetIsBlockInInline() { is_block_in_inline_ = true; }
  // The fragment is opaque for layout and paint, as if it did not exist, as the
  // inline boxes around a block in an inline are.
  void SetIsOpaque() { is_opaque_ = true; }

  // See ConstraintSpace::IsHiddenDueToLayout(), which this starts with.
  void SetIsHiddenDueToLayout(bool value) { is_hidden_due_to_layout_ = value; }

  // Takes over what an inline formatting context's child has to give its
  // container, at `child_offset` with `relative_offset` from `position:
  // relative`.
  void PropagateFromLayoutResultAndFragment(const LayoutResult& child_result,
                                            LogicalOffset child_offset,
                                            LogicalOffset relative_offset);

  // See ConstraintSpace::RequiresContentBeforeBreaking().
  void SetRequiresContentBeforeBreaking(bool b) {
    requires_content_before_breaking_ = b;
  }
  bool RequiresContentBeforeBreaking() const {
    return requires_content_before_breaking_;
  }

  // Downgrade the break appeal if the specified break appeal is lower than any
  // found so far.
  void ClampBreakAppeal(BreakAppeal appeal) {
    break_appeal_ = std::min(break_appeal_, appeal);
  }

  // Report space shortage, i.e. how much more space would have been sufficient
  // to prevent some piece of content from breaking. This information may be
  // used by the column balancer to stretch columns.
  void PropagateSpaceShortage(std::optional<LayoutUnit> space_shortage);

  std::optional<LayoutUnit> MinimalSpaceShortage() const {
    if (minimal_space_shortage_ == kIndefiniteSize) {
      return std::nullopt;
    }
    return minimal_space_shortage_;
  }

  void PropagateTallestUnbreakableBlockSize(LayoutUnit unbreakable_block_size) {
    // We should only calculate the block-size of the tallest piece of
    // unbreakable content during the initial column balancing pass, when we
    // haven't set a tentative fragmentainer block-size yet.
    DCHECK(space_.IsInitialColumnBalancingPass());

    tallest_unbreakable_block_size_ =
        std::max(tallest_unbreakable_block_size_, unbreakable_block_size);
  }

  void SetHasDescendantThatDependsOnPercentageBlockSize(bool b = true) {
    has_descendant_that_depends_on_percentage_block_size_ = b;
  }

  // Returns a layout result that has no fragment, as layout has to start again
  // with what `status` asks for.
  const LayoutResult* Abort(LayoutResult::EStatus status);

 protected:
  FragmentBuilder(const LayoutInputNode& node,
                  const ComputedStyle* style,
                  const ConstraintSpace& space,
                  WritingDirectionMode writing_direction,
                  const BreakToken* previous_break_token);
  ~FragmentBuilder();

  void PropagateFromLayoutResult(const LayoutResult& child_result);
  // Takes over what the container has to know of a child: the positioned boxes
  // that still look for their containing block, and what makes the fragment
  // depend on the space it was laid out in.
  void PropagateFromFragment(const PhysicalFragment& child,
                             LogicalOffset child_offset,
                             LogicalOffset relative_offset,
                             const LayoutInline* inline_container = nullptr);

  // Takes over a child that is an anchor, and the anchors in it. They are kept
  // by their physical place, so that they wait for the size of the fragment.
  void PropagateChildAnchors(const PhysicalFragment& child,
                             LogicalOffset child_offset);
  void PropagateSizeDependentData();

  void Finalize();

  LayoutInputNode node_;
  const ConstraintSpace& space_;
  const scoped_refptr<const ComputedStyle> style_;
  WritingDirectionMode writing_direction_;
  StyleVariant style_variant_ = StyleVariant::kStandard;
  PhysicalFragment::BoxType box_type_ = PhysicalFragment::BoxType::kNormalBox;
  LogicalSize size_;
  LayoutObject* layout_object_ = nullptr;

  // The break tokens from the previous fragment, that's resumed here.
  const BreakToken* previous_break_token_ = nullptr;

  // The break token to store in the resulting fragment.
  const BreakToken* break_token_ = nullptr;

  LayoutUnit bfc_line_offset_;
  std::optional<LayoutUnit> bfc_block_offset_;
  MarginStrut end_margin_strut_;
  ExclusionSpace exclusion_space_;
  std::optional<int> lines_until_clamp_;

  UnpositionedListMarker unpositioned_list_marker_;

  // See LayoutResult::BlockEndAnnotationSpace().
  LayoutUnit block_end_annotation_space_;

  ChildrenVector children_;
  // Those whose anchors wait for the size.
  ChildrenVector children_with_size_dependent_propagation_;
  AnchorMap* anchor_map_ = nullptr;

  // Only used by the BoxFragmentBuilder subclass, but defined here to avoid
  // a virtual function call.
  BreakTokenVector child_break_tokens_;
  const InlineBreakToken* last_inline_break_token_ = nullptr;

  // The best place found so far to break, which layout may go back to.
  const EarlyBreak* early_break_ = nullptr;

  // The appeal of breaking inside this container.
  BreakAppeal break_appeal_ = kBreakAppealPerfect;

  // See LayoutResult::MinimalSpaceShortage() and
  // LayoutResult::TallestUnbreakableBlockSize().
  LayoutUnit minimal_space_shortage_ = kIndefiniteSize;
  LayoutUnit tallest_unbreakable_block_size_ = LayoutUnit::Min();

  // The number of line boxes added.
  int line_count_ = 0;

  HeapValueVector<LogicalOofPositionedNode> oof_positioned_candidates_;
  HeapValueVector<LogicalOofPositionedNode> oof_positioned_descendants_;
  bool oof_candidates_may_have_anchors_ = false;

  AdjoiningObjectTypes adjoining_object_types_ = kAdjoiningNone;
  bool has_adjoining_object_descendants_ = false;
  bool is_self_collapsing_ = false;
  bool is_pushed_by_floats_ = false;
  bool subtree_modified_margin_strut_ = false;
  bool is_new_fc_ = false;
  bool is_block_in_inline_ = false;
  bool is_opaque_ = false;
  bool is_hidden_due_to_layout_ = false;
  bool has_descendant_that_depends_on_percentage_block_size_ = false;
  bool has_orthogonal_fallback_size_descendant_ = false;
  bool may_have_descendant_above_block_start_ = false;
  bool has_final_size_ = false;
  bool requires_content_before_breaking_ = false;

#if DCHECK_IS_ON()
  bool is_may_have_descendant_above_block_start_explicitly_set_ = false;
  bool is_finalized_ = false;
#endif

  friend class LayoutResult;
  friend class PhysicalFragment;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FRAGMENT_BUILDER_H_
