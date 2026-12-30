// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
// Copyright 2022 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A box of the box tree, or a text in it: what every class of box shares.
//
// The box tree mirrors the flat tree of a document: an element with a box has
// one LayoutObject, and so has a text that is laid out. Where a box has to be
// that no element asks for, such as a block around a run of inline content
// among blocks, the tree holds an anonymous one, whose style inherits from its
// parent's. Children go in through AddChild(), which the classes override to
// make those boxes, and out through Destroy() or RemoveChild(), which take
// them away again.
//
// What a box needs until the next layout, it holds as marks:
//
//   SelfNeedsFullLayout(): the box itself.
//   ChildNeedsFullLayout(): a box inside it, of which this is a container.
//   NeedsSimplifiedLayout(): only a positioned box inside it, or the same.
//   IntrinsicLogicalWidthsDirty(): its min-content and max-content size.
//   NeedsCollectInlines(): the text and inline boxes that its lines are from.
//
// Marks go up to the view, so a tree whose view has none needs no layout.
// Every layout starts at the view, and takes over what it finds unmarked.
//
// In contrast to Blink's, it knows nothing of paint, layers, scrolling,
// selection, hit tests or accessibility.
//
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object_hot.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object_inl.h
// Upstream: third_party/blink/renderer/core/layout/layout_object_inlines.h

#ifndef MITTO_LAYOUT_LAYOUT_OBJECT_H_
#define MITTO_LAYOUT_LAYOUT_OBJECT_H_

#include <stdint.h>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/hit_test_phase.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class HitTestLocation;
class HitTestResult;
class LayoutBlockFlow;
class LayoutBox;
class LayoutView;
class LayoutObjectChildList;
class Node;
struct SVGLayoutInfo;
struct SVGLayoutResult;

// The style of an anonymous box in one of `parent_style`.
scoped_refptr<const ComputedStyle> CreateAnonymousStyle(
    const ComputedStyle& parent_style,
    EDisplay display);

enum MarkingBehavior {
  kMarkOnlyThis,
  kMarkContainerChain,
};

enum class ApplyStyleChanges {
  // Takes the style alone, as layout does for the box that it is at.
  kNo,
  kYes,
};

class LayoutObject : public cppgc::GarbageCollected<LayoutObject> {
 public:
  // An anonymous one has no node, and SetDocumentForAnonymous() follows.
  explicit LayoutObject(Node* node);
  LayoutObject(const LayoutObject&) = delete;
  LayoutObject& operator=(const LayoutObject&) = delete;
  virtual ~LayoutObject();

  virtual void Trace(cppgc::Visitor* visitor) const;

  // The name of its class, for tests.
  virtual const char* GetName() const = 0;

  // The tree.

  LayoutObject* Parent() const { return parent_.Get(); }
  LayoutObject* PreviousSibling() const { return previous_.Get(); }
  LayoutObject* NextSibling() const { return next_.Get(); }

  // The virtual calls make these slower than FirstChild() and LastChild(),
  // which the classes with children have.
  LayoutObject* SlowFirstChild() const;
  LayoutObject* SlowLastChild() const;

  // Null for a class without children.
  virtual LayoutObjectChildList* VirtualChildren();
  virtual const LayoutObjectChildList* VirtualChildren() const;

  bool IsDescendantOf(const LayoutObject* ancestor) const;
  // Whether `other`, another box of its tree, comes after it.
  bool IsBeforeInPreOrder(const LayoutObject& other) const;

  // The view at the root of its tree, or null in a tree that has none.
  LayoutView* View() const;

  LayoutObject* NextInPreOrder() const;
  LayoutObject* NextInPreOrder(const LayoutObject* stay_within) const;
  LayoutObject* NextInPreOrderAfterChildren() const;
  LayoutObject* NextInPreOrderAfterChildren(
      const LayoutObject* stay_within) const;
  LayoutObject* PreviousInPreOrder() const;

  virtual bool CanHaveChildren() const;
  virtual bool IsChildAllowed(LayoutObject* child,
                              const ComputedStyle& style) const;
  // Adds `new_child` before `before_child`, or last for null. `before_child`
  // may be in an anonymous box inside this one, and `new_child` may end up in
  // one.
  virtual void AddChild(LayoutObject* new_child,
                        LayoutObject* before_child = nullptr);
  virtual void RemoveChild(LayoutObject* old_child);
  void Remove() {
    if (Parent()) {
      Parent()->RemoveChild(this);
    }
  }

  // Takes it out of the tree for good, and its anonymous children with it. Its
  // other children are gone by then.
  void Destroy();
  // The same for the box of a node, with the anonymous boxes around it that
  // hold nothing else.
  void DestroyAndCleanupAnonymousWrappers();
  bool BeingDestroyed() const { return being_destroyed_; }

  // Whether it or a box in it may be an anchor. It can say so of one that has
  // none any more.
  bool MayContainAnchor() const { return may_contain_anchor_; }
  virtual void MarkMayContainAnchor();

  // What it is.

  bool IsBoxModelObject() const { return HasType(kBoxModelObject); }
  bool IsBox() const { return HasType(kBox); }
  bool IsText() const { return HasType(kText); }
  bool IsBR() const { return HasType(kBR); }
  bool IsWordBreak() const { return HasType(kWordBreak); }
  bool IsFlexibleBox() const { return HasType(kFlexibleBox); }
  bool IsLayoutBlock() const { return HasType(kBlock); }
  bool IsLayoutBlockFlow() const { return HasType(kBlockFlow); }
  bool IsLayoutTextCombine() const { return HasType(kTextCombine); }
  bool IsLayoutGrid() const { return HasType(kGrid); }
  bool IsLayoutInline() const { return HasType(kInline); }
  bool IsLayoutReplaced() const { return HasType(kReplaced); }
  // Few ask about these, so they take no bit. A <video> and an <audio> have a
  // LayoutImage too.
  virtual bool IsLayoutImage() const;
  // Whether it is a LayoutImage of neither of those two.
  virtual bool IsImage() const;
  virtual bool IsCanvas() const;
  virtual bool IsLayoutEmbeddedContent() const;
  // Whether it is the box of a <frame> in a <frameset>, or that of a
  // <frameset>.
  virtual bool IsFrame() const;
  virtual bool IsFrameSet() const;
  virtual bool IsVideo() const;
  // Whether it is a replaced box of the normal flow that starts a stacking
  // context and yet is not stacked, but keeps its place among the boxes beside
  // it.
  virtual bool IsReplacedNormalFlowStackingContext() const;
  bool IsQuote() const { return HasType(kQuote); }
  bool IsCounter() const { return HasType(kCounter); }
  bool IsLayoutListItem() const { return HasType(kListItem); }
  bool IsInlineListItem() const { return HasType(kInlineListItem); }
  bool IsListItem() const { return IsLayoutListItem() || IsInlineListItem(); }
  bool IsLayoutInsideListMarker() const { return HasType(kInsideListMarker); }
  bool IsLayoutOutsideListMarker() const { return HasType(kOutsideListMarker); }
  bool IsListMarker() const {
    return IsLayoutInsideListMarker() || IsLayoutOutsideListMarker();
  }
  // A block whose children lay out as ruby, as `display: block ruby` asks.
  bool IsRuby() const { return HasType(kRuby); }
  bool IsLayoutView() const { return HasType(kView); }
  bool IsTable() const { return HasType(kTable); }
  // Whether its element is a button, or an input that looks like one.
  bool IsButtonOrInputButton() const;
  // A drop-down `select`.
  bool IsMenuList() const;
  // The box of a text field, of a <textarea> or of either, and that of the
  // inner editor in it.
  virtual bool IsTextField() const;
  virtual bool IsTextArea() const;
  bool IsTextControl() const { return IsTextArea() || IsTextField(); }
  virtual bool IsTextControlInnerEditor() const;
  virtual bool IsFieldset() const;
  // Whether it can be the rendered legend of a fieldset.
  bool IsRenderedLegendCandidate() const;
  // Return true if this is the "rendered legend" of a fieldset. They get
  // special treatment, in that they establish a new formatting context, and
  // shrink to fit if no logical width is specified.
  bool IsRenderedLegend() const;
  bool IsTableCaption() const { return HasType(kTableCaption); }
  bool IsTableCell() const { return HasType(kTableCell); }
  bool IsLayoutTableCol() const { return HasType(kTableCol); }
  bool IsTableRow() const { return HasType(kTableRow); }
  bool IsTableSection() const { return HasType(kTableSection); }

  // Whether an element of SVG made it, and what for. The box of an outermost
  // svg is a replaced one in CSS's layout, and the boxes in it are laid out by
  // it.
  bool IsSVG() const { return GetSvgType() != SvgType::kNone; }
  bool IsSVGRoot() const { return GetSvgType() == SvgType::kRoot; }
  bool IsSVGChild() const { return IsSVG() && !IsSVGRoot(); }
  bool IsTextOrSVGChild() const { return IsText() || IsSVGChild(); }
  bool IsSVGShape() const { return GetSvgType() == SvgType::kShape; }
  bool IsSVGContainer() const {
    return IsSVGTransformableContainer() || IsSVGHiddenContainer();
  }
  // An svg in another is one too.
  bool IsSVGTransformableContainer() const {
    return GetSvgType() == SvgType::kTransformableContainer ||
           IsSVGViewportContainer();
  }
  bool IsSVGViewportContainer() const {
    return GetSvgType() == SvgType::kViewportContainer;
  }
  bool IsSVGHiddenContainer() const {
    return GetSvgType() == SvgType::kHiddenContainer;
  }
  bool IsSVGImage() const { return GetSvgType() == SvgType::kImage; }
  // The box of a <foreignObject>, a block with CSS's layout in it.
  bool IsSVGForeignObject() const {
    return GetSvgType() == SvgType::kForeignObject;
  }
  // The box of a <text>, a block whose lines hold the inline boxes in it and
  // the texts.
  bool IsSVGText() const { return GetSvgType() == SvgType::kText; }
  bool IsSVGInline() const {
    return GetSvgType() == SvgType::kInline || IsSVGTSpan() || IsSVGTextPath();
  }
  bool IsSVGTSpan() const { return GetSvgType() == SvgType::kTSpan; }
  bool IsSVGTextPath() const { return GetSvgType() == SvgType::kTextPath; }
  bool IsSVGInlineText() const { return GetSvgType() == SvgType::kInlineText; }
  // Whether it is one of a <text> or in one, which CSS's layout lays out.
  bool IsSVGTextOrInTextContent() const {
    return IsSVGText() || IsSVGInline() || IsSVGInlineText();
  }

  bool IsTablePart() const {
    return IsTableCell() || IsLayoutTableCol() || IsTableCaption() ||
           IsTableRow() || IsTableSection();
  }
  bool IsDocumentElement() const;
  // Whether it is the box of an HTML body element, whatever its `display`.
  bool IsBody() const;
  // Whether it is in the top layer, as a modal dialog is.
  bool IsInTopLayer() const;

  // Whether no node made it. A pseudo-element's box is not anonymous, but the
  // texts in it are.
  bool IsAnonymous() const { return is_anonymous_; }
  // A block that its parent made to hold inline content.
  bool IsAnonymousBlockFlow() const {
    return IsAnonymous() && IsLayoutBlockFlow() &&
           Style().Display() == EDisplay::kBlock;
  }

  bool IsFloating() const { return is_floating_; }
  bool IsOutOfFlowPositioned() const {
    return positioned_state_ == kIsOutOfFlowPositioned;
  }
  bool IsRelPositioned() const {
    return positioned_state_ == kIsRelativelyPositioned;
  }
  bool IsStickyPositioned() const {
    return positioned_state_ == kIsStickyPositioned;
  }
  bool IsFixedPositioned() const {
    return IsOutOfFlowPositioned() &&
           Style().GetPosition() == EPosition::kFixed;
  }
  bool IsAbsolutePositioned() const {
    return IsOutOfFlowPositioned() &&
           Style().GetPosition() == EPosition::kAbsolute;
  }
  bool IsPositioned() const {
    return positioned_state_ != kIsStaticallyPositioned;
  }
  bool IsFloatingOrOutOfFlowPositioned() const {
    return IsFloating() || IsOutOfFlowPositioned();
  }

  // Whether a text of white space after it may show or not because of it.
  //
  // Outside list markers are in-flow but behave kind of out-of-flowish.
  // We include them here to prevent code like '<li> <ol></ol></li>' from
  // generating an anonymous block box for the whitespace between the marker
  // and the <ol>.
  bool AffectsWhitespaceSiblings() const {
    return !IsFloatingOrOutOfFlowPositioned() && !IsLayoutOutsideListMarker();
  }
  // Whether a child has gone since the boxes were last made, so that the texts
  // of white space among the others are to be looked at again.
  bool WhitespaceChildrenMayChange() const {
    return whitespace_children_may_change_;
  }
  void SetWhitespaceChildrenMayChange(bool may_change) {
    whitespace_children_may_change_ = may_change;
  }

  // Whether it is inline-level: text, an inline box or an atomic inline.
  bool IsInline() const { return is_inline_; }
  bool IsAtomicInline() const { return IsInline() && IsBox(); }
  bool IsInlineRuby() const {
    return IsLayoutInline() && Style().Display() == EDisplay::kRuby;
  }
  bool IsInlineRubyText() const {
    return IsLayoutInline() && Style().Display() == EDisplay::kRubyText;
  }
  // The anonymous block that holds the block-level children of an inline box.
  bool IsBlockInInline() const {
    return IsAnonymous() && !IsInline() && !IsFloatingOrOutOfFlowPositioned() &&
           Parent() && Parent()->IsLayoutInline();
  }

  // Whether its children are inline-level, beside floats and positioned boxes.
  // A block container's are either that or block-level.
  bool ChildrenInline() const { return children_inline_; }
  void SetChildrenInline(bool children_inline) {
    children_inline_ = children_inline;
  }

  bool IsHorizontalWritingMode() const { return is_horizontal_writing_mode_; }
  // The same, or sideways, where the lines are those of horizontal text.
  bool IsHorizontalTypographicMode() const;

  // Whether something of it is clipped where it goes beyond the box, which
  // takes an `overflow` that the box's class respects, or paint containment.
  bool HasNonVisibleOverflow() const { return has_non_visible_overflow_; }
  bool IsScrollContainer() const {
    // A replaced element does not scroll. Any `overflow` but `visible` is like
    // `clip` there. The class of another box may not respect it at all.
    return !IsLayoutReplaced() && HasNonVisibleOverflow() &&
           Style().IsScrollContainer();
  }

  // The node and the style.

  // Null for an anonymous one.
  Node* GetNode() const { return is_anonymous_ ? nullptr : node_.Get(); }
  // Returns the DOM node, or nullptr if it's anonymous or a pseudo element.
  Node* NonPseudoNode() const;
  // True if style makes it rather than a node: it is anonymous, or of a
  // pseudo element. The first letter of a text node is of that node.
  bool IsStyleGenerated() const;
  // The node as an element: null for an anonymous one, a text and the view.
  Element* GetElement() const;
  Document& GetDocument() const;

  // Whether it has children that `content-visibility` hides, which only a read
  // of their geometry gave boxes, so that nothing of them shows. What else it
  // hides has no box.
  bool ChildPaintBlockedByDisplayLock() const;

  bool HasStyle() const { return static_cast<bool>(style_); }
  const ComputedStyle& Style() const {
    DCHECK(style_);
    return *style_;
  }
  // The style that it has in the first formatted line of a block. No element
  // has a ::first-line style here yet, so it is the same one.
  const ComputedStyle& FirstLineStyleRef() const { return Style(); }
  const ComputedStyle& Style(bool first_line) const {
    return first_line ? FirstLineStyleRef() : Style();
  }
  // Whether it has a first formatted line, which ::first-line and
  // ::first-letter style: only block containers do.
  bool CanHaveFirstLineOrLetter() const;

  // Gives it `new_style`, and marks it for layout where the two differ. In
  // contrast to Blink, which tells the properties that move a box from those
  // that only paint it, any difference does.
  void SetStyle(scoped_refptr<const ComputedStyle> new_style,
                ApplyStyleChanges apply_changes = ApplyStyleChanges::kYes);
  // The same with the style that it has, whose effect on the box has changed.
  void ReapplyStyle() { StyleDidChange(&Style(), Style()); }

  // The box that scrolls the text which its `text-overflow` is for.
  virtual const LayoutObject* ScrollerForTextOverflow() const;
  // The style of an anonymous child, which starts from CreateAnonymousStyle().
  virtual scoped_refptr<const ComputedStyle> CreateAnonymousChildStyle(
      EDisplay display) const;

  // Whether `overflow` counts for it. Otherwise HasNonVisibleOverflow() is
  // false, and it gets no scrollable area, whatever its overflow.
  virtual bool RespectsCSSOverflow() const;

  // Containment of the style, for the boxes that may have it.
  bool ShouldApplyPaintContainment(const ComputedStyle& style) const {
    return style.ContainsPaint() && IsEligibleForPaintOrLayoutContainment();
  }
  bool ShouldApplyPaintContainment() const {
    return ShouldApplyPaintContainment(Style());
  }
  bool ShouldApplyLayoutContainment(const ComputedStyle& style) const {
    return style.ContainsLayout() && IsEligibleForPaintOrLayoutContainment();
  }
  bool ShouldApplyLayoutContainment() const {
    return ShouldApplyLayoutContainment(Style());
  }
  bool ShouldApplySizeContainment() const {
    return Style().ContainsSize() && IsEligibleForSizeContainment();
  }
  bool ShouldApplyInlineSizeContainment() const {
    return Style().ContainsInlineSize() && IsEligibleForSizeContainment();
  }
  bool ShouldApplyBlockSizeContainment() const {
    return Style().ContainsBlockSize() && IsEligibleForSizeContainment();
  }

  // The containers.

  // Says whether a walk up to a container passed a given ancestor, as
  // Blink's LayoutObject::AncestorSkipInfo does for the mappings of
  // coordinates, which then stop there.
  class AncestorSkipInfo {
    CPPGC_STACK_ALLOCATED();

   public:
    explicit AncestorSkipInfo(const LayoutObject* ancestor)
        : ancestor_(ancestor) {}

    // Update skip info output based on the layout object passed.
    void Update(const LayoutObject& object) {
      if (&object == ancestor_) {
        ancestor_skipped_ = true;
      }
    }

    bool AncestorSkipped() const { return ancestor_skipped_; }

   private:
    // Input: A potential ancestor to look for. If we walk past this one while
    // walking the ancestry in search of some containing block, ancestorSkipped
    // will be set to true.
    const LayoutObject* ancestor_;
    // Output: Set to true if |ancestor| was walked past while walking the
    // ancestry.
    bool ancestor_skipped_ = false;
  };

  // What the box's position is computed against: the parent, but for a
  // positioned box the ancestor that its position names, which may be an
  // inline box. Null for the view, and in a tree that has none. `skip_info`
  // learns whether the walk went past its ancestor.
  LayoutObject* Container(AncestorSkipInfo* skip_info = nullptr) const;
  // Whether `object` is the object itself or on the way up by Container().
  bool IsContainedBy(const LayoutObject* object) const;
  // What it would be if the box were absolutely positioned.
  LayoutObject* ContainerForAbsolutePosition(
      AncestorSkipInfo* skip_info = nullptr) const;
  // The box that Container() is or is in.
  LayoutBox* ContainingBlock() const;
  // The block whose fragment items hold this object's: the block of the
  // inline formatting context that it is in.
  LayoutBlockFlow* FragmentItemsContainer() const;
  // Whether its first fragment item can be read: the block that holds its
  // lines does not need layout.
  bool IsFirstInlineFragmentSafe() const;
  // The same for a box of the position `absolute` or `fixed` in this one.
  LayoutBox* ContainingBlockForAbsolutePosition() const;
  LayoutBox* ContainingBlockForFixedPosition() const;
  // The nearest box that scrolls it, or null in a tree without a view.
  LayoutBox* ContainingScrollContainer() const;
  // Itself where it is a box, else its ContainingBlock().
  LayoutBox* InclusiveContainingBlock();
  // The multicol container that breaks this into columns, or null. A box that
  // spans all the columns of one is broken by the next one around it.
  LayoutBox* ContainingFragmentationContextRoot() const;
  // The nearest box around it, itself included.
  LayoutBox* EnclosingBox() const;

  // Whether it is the containing block of the positioned boxes in it whose
  // position is `position`.
  bool CanContainOutOfFlowPositionedElement(EPosition position) const {
    return (position == EPosition::kAbsolute &&
            CanContainAbsolutePositionObjects()) ||
           (position == EPosition::kFixed && CanContainFixedPositionObjects());
  }
  bool CanContainAbsolutePositionObjects() const {
    return can_contain_absolute_position_objects_;
  }
  bool CanContainFixedPositionObjects() const {
    return can_contain_fixed_position_objects_;
  }

  // The columns.

  // Whether it lays its content out in columns.
  bool IsMulticolContainer() const { return is_multicol_container_; }
  // Whether a multicol container is among its ancestors. It need not take part
  // in the columns: it may be in a positioned box that the multicol container
  // does not contain, or in one that does not break.
  bool IsInsideMulticol() const { return is_inside_multicol_; }
  // For a box that is to go into a parent, as its first style already asks.
  void SetIsInsideMulticol(bool is_inside_multicol) {
    is_inside_multicol_ = is_inside_multicol;
  }
  void SetIsInsideMulticolIncludingDescendants(bool inside_multicol);
  // Whether it is treated as a column spanner. `column-span: all` does not make
  // it one alone: it has to be a block-level box in the flow of the block
  // formatting context that the columns establish.
  virtual bool IsValidColumnSpannerInTree() const;
  bool IsColumnSpanAll() const {
    return Style().GetColumnSpan() == EColumnSpan::kAll &&
           IsValidColumnSpannerInTree();
  }

  // The marks.

  bool NeedsLayout() const {
    return self_needs_full_layout_ || child_needs_full_layout_ ||
           needs_simplified_layout_;
  }
  bool NeedsSimplifiedLayoutOnly() const {
    return needs_simplified_layout_ && !self_needs_full_layout_ &&
           !child_needs_full_layout_;
  }
  bool SelfNeedsFullLayout() const { return self_needs_full_layout_; }
  bool ChildNeedsFullLayout() const { return child_needs_full_layout_; }
  bool NeedsSimplifiedLayout() const { return needs_simplified_layout_; }
  bool EverHadLayout() const { return ever_had_layout_; }

  void SetNeedsLayout(MarkingBehavior mark_parents = kMarkContainerChain);
  void SetNeedsLayoutAndIntrinsicWidthsRecalc();
  void SetChildNeedsLayout(MarkingBehavior mark_parents = kMarkContainerChain);
  void SetNeedsSimplifiedLayout();
  void ClearNeedsLayout();
  // Marks its containers up to the view for what it needs itself.
  void MarkContainerChainForLayout();
  // The part of it that says that Blink lays the containers out. It goes up to
  // the view too, or only to a box that Blink lays out by itself as long as the
  // view needs no layout.
  void SetContainersNeedLayoutInBlink();
  // Whether all that it needs a layout for is what Blink does not lay it out
  // for, such as another transform.
  bool NeedsLayoutButNotInBlink() const {
    return NeedsLayout() && !needs_layout_in_blink_;
  }
  // The box that it is laid out with, which is the block for what is in a line.
  LayoutObject* LaidOutWith();
  // Marks every box between a positioned one and its containing block, as
  // their last results may hold the place that it would have had in the flow.
  // The same for a column spanner, which their results hold as well.
  void MarkParentForSpannerOrOutOfFlowPositionedChange();

  bool IntrinsicLogicalWidthsDirty() const {
    return intrinsic_logical_widths_dirty_;
  }
  virtual void SetIntrinsicLogicalWidthsDirty(
      MarkingBehavior mark_parents = kMarkContainerChain);
  void ClearIntrinsicLogicalWidthsDirty() {
    intrinsic_logical_widths_dirty_ = false;
  }

  // Whether the columns that a table keeps are to be computed again, which any
  // layout that the table needs asks for.
  bool IsTableColumnConstraintsDirty() const {
    return is_table_column_constraints_dirty_;
  }
  void SetTableColumnConstraintsDirty(bool is_dirty) {
    is_table_column_constraints_dirty_ = is_dirty;
  }

  // Whether a change of its style may have moved it since Blink would last have
  // laid it out, so that no scroll makes up for that.
  bool ScrollAnchorDisablingStyleChanged() const {
    return scroll_anchor_disabling_style_changed_;
  }
  void SetScrollAnchorDisablingStyleChanged(bool changed) {
    scroll_anchor_disabling_style_changed_ = changed;
  }
  // Says so of the scroller around it, as it goes into the flow or out of it.
  void SetScrollAnchorDisablingStyleChangedOnAncestor();

  // Whether PaintTiming has recorded the text that it has around it.
  bool HasRecordedTextPaint() const { return has_recorded_text_paint_; }
  void SetHasRecordedTextPaint() const { has_recorded_text_paint_ = true; }

  // ShouldCheckLayoutForPaintInvalidation(), as far as a layout sets it: Blink
  // laid it out or put it elsewhere since LayoutShifts last looked at it.
  bool ShouldCheckLayoutForShifts() const {
    return should_check_layout_for_shifts_;
  }
  void SetShouldCheckLayoutForShifts() {
    should_check_layout_for_shifts_ = true;
  }
  void ClearShouldCheckLayoutForShifts() const {
    should_check_layout_for_shifts_ = false;
  }

  // Whether its last results are not to be used again, as they are from a
  // layout that did not come to its end.
  bool ShouldSkipLayoutCache() const { return should_skip_layout_cache_; }
  void SetShouldSkipLayoutCache(bool skip) { should_skip_layout_cache_ = skip; }

  // Whether the ellipsis of its line hides it, an atomic inline, which its
  // line's layout tells.
  bool IsTruncated() const { return is_truncated_; }
  void SetIsTruncated(bool is_truncated) { is_truncated_ = is_truncated; }
  // Grid item placement is cached on `LayoutGrid`. While this is set, the
  // cached item placements are invalid.
  bool IsGridPlacementDirty() const { return is_grid_placement_dirty_; }
  void SetGridPlacementDirty(bool b) { is_grid_placement_dirty_ = b; }
  // Subgrid `MinMaxSizes` are cached on `LayoutGrid`. While this is set, a
  // subgrid's cached `MinMaxSizes` are invalid.
  bool IsSubgridMinMaxSizesCacheDirty() const {
    return is_subgrid_min_max_sizes_cache_dirty_;
  }
  void SetSubgridMinMaxSizesCacheDirty(bool b) {
    is_subgrid_min_max_sizes_cache_dirty_ = b;
  }

  bool NeedsCollectInlines() const { return needs_collect_inlines_; }
  void SetNeedsCollectInlines();
  // Marks this box alone, and none that it is in.
  void SetSelfNeedsCollectInlines() { needs_collect_inlines_ = true; }
  void SetChildNeedsCollectInlines();

  // InvalidateSubtreeLayoutForFontUpdates() for one box: marks it for layout
  // unless its font has been in use since the page's faces last changed.
  virtual void InvalidateLayoutForFontUpdates();
  void ClearNeedsCollectInlines() { needs_collect_inlines_ = false; }

  // Whether the lines of a block hold it, as the last layout of them left it.
  bool IsInInlineFormattingContext() const {
    return is_in_inline_formatting_context_;
  }
  void SetIsInInlineFormattingContext(bool is_in) {
    // The items of its last lines are not its any more.
    if (is_in_inline_formatting_context_ && !is_in) {
      ClearFirstInlineFragmentItemIndex();
    }
    is_in_inline_formatting_context_ = is_in;
  }

  // Return true if |this| produces one or more inline fragments, including
  // whitespace-only text fragments.
  virtual bool HasInlineFragments() const;

  // The index of the first fragment item of the lines that holds it, counted
  // from 1 over the items of all the fragments of its block, or 0.
  virtual uint32_t FirstInlineFragmentItemIndex() const;
  virtual void ClearFirstInlineFragmentItemIndex() {}
  virtual void SetFirstInlineFragmentItemIndex(uint32_t) {}

  // SVG.

  // The bounds of the shapes in it, without and with their strokes and with
  // all that they paint, in its own coordinates.
  virtual gfx::RectF ObjectBoundingBox() const;
  virtual gfx::RectF StrokeBoundingBox() const;
  virtual gfx::RectF DecoratedBoundingBox() const;

  // The transform from its own coordinates to those of its parent, and the part
  // of it that comes from `transform`.
  virtual AffineTransform LocalToSVGParentTransform() const;
  virtual AffineTransform LocalSVGTransform() const;

  // Lays out a box in an svg.
  virtual SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info);
  // The next layout is to compute the transform again.
  virtual void SetNeedsTransformUpdate() {}
  // The image of an <image> has come, or changed.
  virtual void ImageChanged() {}

  // The hit test of a box in an svg, where `hit_test_location` is in the
  // coordinates of its parent. Returns whether the hit test is to stop. The
  // functions of box_fragment_painter.h test any other box.
  virtual bool NodeAtPoint(HitTestResult& result,
                           const HitTestLocation& hit_test_location,
                           const PhysicalOffset& accumulated_offset,
                           HitTestPhase phase);

  // Whether it or a box in it depends on the size of the viewport around it, as
  // the last layout found.
  bool HasViewportDependence() const { return has_viewport_dependence_; }
  void SetHasViewportDependence(bool has_viewport_dependence) {
    has_viewport_dependence_ = has_viewport_dependence;
  }

 protected:
  // What of SVG it is the box of. Blink asks virtual functions.
  enum class SvgType : unsigned {
    kNone,
    kRoot,
    kShape,
    kTransformableContainer,
    kViewportContainer,
    kHiddenContainer,
    kText,
    kInline,
    kTSpan,
    kInlineText,
    kImage,
    kForeignObject,
    kTextPath,
    // More than 15 take more bits of `svg_type_`.
  };
  void SetSvgType(SvgType type) { svg_type_ = static_cast<unsigned>(type); }
  SvgType GetSvgType() const { return static_cast<SvgType>(svg_type_); }

  // The classes that it is of. The constructor of each adds its own, as calls
  // to find out would be virtual, and layout makes many of them.
  enum Type : uint32_t {
    kBoxModelObject = 1 << 0,
    kBox = 1 << 1,
    kText = 1 << 2,
    kBR = 1 << 3,
    kWordBreak = 1 << 4,
    kFlexibleBox = 1 << 5,
    kBlock = 1 << 6,
    kBlockFlow = 1 << 7,
    kGrid = 1 << 8,
    kInline = 1 << 9,
    kReplaced = 1 << 10,
    kView = 1 << 11,
    kTable = 1 << 12,
    kTableCaption = 1 << 13,
    kTableCell = 1 << 14,
    kTableCol = 1 << 15,
    kTableRow = 1 << 16,
    kTableSection = 1 << 17,
    kCounter = 1 << 18,
    kSemiReplaced = 1 << 19,
    kTextFragment = 1 << 20,
    kQuote = 1 << 21,
    kRuby = 1 << 22,
    kTextCombine = 1 << 23,
    kListItem = 1 << 24,
    kInlineListItem = 1 << 25,
    kInsideListMarker = 1 << 26,
    kOutsideListMarker = 1 << 27,
  };
  void AddType(Type type) { types_ |= type; }
  bool HasType(Type type) const { return types_ & type; }

  // https://www.w3.org/TR/css-contain-1/#containment-paint
  bool IsEligibleForPaintOrLayoutContainment() const {
    return IsBox() && !IsTableSection() && !IsTableRow() && !IsLayoutTableCol();
  }
  // https://www.w3.org/TR/css-contain-1/#containment-size
  bool IsEligibleForSizeContainment() const {
    return IsEligibleForPaintOrLayoutContainment() && !IsTable() &&
           !IsTableCell();
  }

  enum PositionedState {
    kIsStaticallyPositioned = 0,
    kIsRelativelyPositioned = 1,
    kIsOutOfFlowPositioned = 2,
    kIsStickyPositioned = 3,
  };
  static PositionedState ToPositionedState(EPosition position);

  void SetDocumentForAnonymous(Document& document);

  // SetStyle()'s steps. `old_style` is null for the first style.
  virtual void StyleWillChange(const ComputedStyle* old_style,
                               const ComputedStyle& new_style) {}
  virtual void StyleDidChange(const ComputedStyle* old_style,
                              const ComputedStyle& new_style);

  // Gives the anonymous boxes in it a style of its new one. An anonymous box
  // for which AnonymousHasStylePropagationOverride() holds gets its own from
  // somewhere else.
  void PropagateStyleToAnonymousChildren();
  virtual bool AnonymousHasStylePropagationOverride() const;

  // Whether each font that it is laid out by has been in use since the page's
  // faces last changed.
  virtual bool IsFontFallbackValid() const;

  virtual void InsertedIntoTree();
  virtual void WillBeRemovedFromTree() {}
  virtual void WillBeDestroyed();

  // Whether a child would stand in a table that this box is not.
  bool RequiresAnonymousTableWrappers(const LayoutObject* new_child) const;

  bool ComputeIsFixedContainer(const ComputedStyle& style) const;
  bool ComputeIsAbsoluteContainer(const ComputedStyle& style,
                                  bool is_fixed_container) const;

  void SetFloating(bool is_floating) { is_floating_ = is_floating; }
  void SetInline(bool is_inline) { is_inline_ = is_inline; }
  void SetPositionState(PositionedState state) { positioned_state_ = state; }
  void SetIsHorizontalWritingMode(bool is_horizontal) {
    is_horizontal_writing_mode_ = is_horizontal;
  }
  void SetHasNonVisibleOverflow(bool has_non_visible_overflow) {
    has_non_visible_overflow_ = has_non_visible_overflow;
  }
  void SetCanContainAbsolutePositionObjects(bool can_contain) {
    can_contain_absolute_position_objects_ = can_contain;
  }
  void SetCanContainFixedPositionObjects(bool can_contain) {
    can_contain_fixed_position_objects_ = can_contain;
  }
  void SetIsMulticolContainer(bool is_multicol_container) {
    is_multicol_container_ = is_multicol_container;
  }

 private:
  friend class LayoutObjectChildList;

  void SetParent(LayoutObject* parent);
  void SetPreviousSibling(LayoutObject* previous) { previous_ = previous; }
  void SetNextSibling(LayoutObject* next) { next_ = next; }

  LayoutObject* ContainerForFixedPosition(
      AncestorSkipInfo* skip_info = nullptr) const;
  LayoutObject* ContainerForColumnSpanner(
      AncestorSkipInfo* skip_info = nullptr) const;

  void InvalidateContainerIntrinsicLogicalWidths();

  // SetNeedsLayoutAndIntrinsicWidthsRecalc() for a change of its style for
  // which Blink lays out at most its containing block.
  void SetNeedsLayoutButNotInBlink();
  // The part of MarkContainerChainForLayout() that says that mitto lays the
  // containers out.
  void MarkContainerChain();

  // The document for an anonymous one.
  cppgc::Member<Node> node_;
  cppgc::Member<LayoutObject> parent_;
  cppgc::Member<LayoutObject> previous_;
  cppgc::Member<LayoutObject> next_;

  scoped_refptr<const ComputedStyle> style_;

  uint32_t types_ = 0;
  // Unsigned, as Blink has it: a bit-field of an enum is signed in the
  // Windows ABI, where kIsOutOfFlowPositioned would read back as -2.
  unsigned positioned_state_ : 2 = kIsStaticallyPositioned;  // PositionedState
  // Beside it, as only bit-fields of types of the same size share their bytes
  // in the Windows ABI.
  unsigned svg_type_ : 4 = 0;  // SvgType
  bool is_anonymous_ : 1;
  bool is_floating_ : 1 = false;
  bool is_inline_ : 1 = true;
  bool is_horizontal_writing_mode_ : 1 = true;
  bool children_inline_ : 1 = false;
  bool has_non_visible_overflow_ : 1 = false;
  bool can_contain_absolute_position_objects_ : 1 = false;
  bool can_contain_fixed_position_objects_ : 1 = false;
  bool is_multicol_container_ : 1 = false;
  bool is_inside_multicol_ : 1 = false;

  bool self_needs_full_layout_ : 1 = false;
  bool child_needs_full_layout_ : 1 = false;
  bool needs_simplified_layout_ : 1 = false;
  bool ever_had_layout_ : 1 = false;
  bool should_skip_layout_cache_ : 1 = false;
  bool intrinsic_logical_widths_dirty_ : 1 = false;
  bool needs_collect_inlines_ : 1 = false;
  bool is_in_inline_formatting_context_ : 1 = false;
  bool is_truncated_ : 1 = false;
  bool is_grid_placement_dirty_ : 1 = true;
  bool is_subgrid_min_max_sizes_cache_dirty_ : 1 = true;
  bool is_table_column_constraints_dirty_ : 1 = false;
  bool scroll_anchor_disabling_style_changed_ : 1 = false;
  // Whether Blink lays it out too where it needs a layout, which ends what a
  // change of its style says of scroll anchoring. If so, it does the same for
  // each of its containers up to the one that it starts at.
  bool needs_layout_in_blink_ : 1 = false;

  bool may_contain_anchor_ : 1 = false;
  bool whitespace_children_may_change_ : 1 = false;
  bool being_destroyed_ : 1 = false;
  bool has_viewport_dependence_ : 1 = false;
  mutable bool has_recorded_text_paint_ : 1 = false;
  mutable bool should_check_layout_for_shifts_ : 1 = true;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_OBJECT_H_
