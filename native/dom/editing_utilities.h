// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What Blink's editing code asks of nodes.
//
// Whether a node is editable is a matter of its styles: contenteditable and
// design mode give an element a -webkit-user-modify that its descendants
// inherit, which pseudo_class_state.cc's IsEditableOrEditingHost() reads from
// the attributes alone instead. The styles are up to date first.
//
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.h

#ifndef MITTO_DOM_EDITING_UTILITIES_H_
#define MITTO_DOM_EDITING_UTILITIES_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/visible_units.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class Document;
class Element;
class Node;

// Blink's IsEditable(): the nearest HTML element or document of `node`'s
// inclusive ancestors whose style says read-only or read-write decides; an
// inert one is read-only, and so is one with an inert attribute and no
// style. False for a pseudo-element, and in a document that no frame shows.
bool IsEditable(const Node& node);
// Whether a user may put more than text there too: not in a
// `contenteditable=plaintext-only`.
bool IsRichlyEditable(const Node& node);
// Whether an edit may change the children of `parent`: it is editable, or no
// window shows it, as what an edit puts together before it goes in.
bool CanEditChildrenOf(const Node& parent);
// Blink's IsRootEditableElement(): an editable element whose parent is not,
// or the body: an editing host.
bool IsRootEditableElement(const Element& element);
// Blink's RootEditableElement(): the outermost element of the editable nodes
// from `node` up, which stops at the body, or null.
const Element* RootEditableElementOf(const Node& node);

// The same of the node that holds a position, where a table stands for its
// parent, and a document is not editable. False and null for a null position.
bool IsEditablePosition(const Position& position);
bool IsEditablePosition(const PositionInFlatTree& position);
const Element* RootEditableElementOf(const Position& position);
const Element* RootEditableElementOf(const PositionInFlatTree& position);

// Whether a user may put more than text at `position`.
bool IsRichlyEditablePosition(const Position& position);

// The outermost editable node around `position` up to the body, even of those
// that something that is not editable parts, or null.
const Node* HighestEditableRoot(const Position& position);
const Node* HighestEditableRoot(const PositionInFlatTree& position);

// Blink's Node::CanContainRangeEndPoint(): whether a position may be in
// `node`. None may be in what shows something else than its content, as an
// image, a frame or a form control does.
bool CanContainRangeEndPoint(const Node& node);
// Whether editing passes over the content of `node`: no position may be in
// it, or it is an empty node that is not editable in one that is.
bool EditingIgnoresContent(const Node& node);
// Blink's CanHaveChildrenForEditing(): whether a position may be beside a
// child of `node`.
bool CanHaveChildrenForEditing(const Node& node);
// Whether `node` has no children, or has children which are ignored for the
// purposes of editing.
bool IsAtomicNode(const Node& node);
// Whether the text in the user agent's shadow tree of `node` is a value that a
// user edits: a textarea, or an input of a type with a text field.
bool IsTextControl(const Node& node);
// Whether a selection from outside `node` stays outside: a text control or a
// select.
bool IsUserSelectContain(const Node& node);
// Whether `node` is an HTML element whose local name is `name`.
bool IsHTMLElementNamed(const Node& node, std::u16string_view name);
// Whether `node` is a span that holds a tab, as edits make them:
// `<span style="white-space:pre">`. Brings the styles up to date.
bool IsTabSpanElement(const Node& node);
// The one that `node`, a text, is in, or null.
Element* TabSpanElementOf(const Node& node);
// A new one, with `tabs` in it, or a tab.
Element* CreateTabSpanElement(Document& document,
                              const std::u16string& tabs = u"\t");
// The nearest link around `position`, itself null for none, or null.
Element* EnclosingAnchorElement(const Position& position);
// Whether `node` is a table with a box.
bool IsDisplayInsideTable(const Node* node);
// Whether `node` has a box that is not in a line, and whether that is a
// table's, an image's or an hr's.
bool IsEnclosingBlock(const Node& node);
bool IsRenderedAsNonInlineTableImageOrHR(const Node& node);

// Blink's AdjustForEditingBoundary() of a position that a hit test found. One
// whose container is not editable goes to an editable position that looks the
// same, after it or else before it, if there is one, and otherwise one whose
// anchor is editable to its offset in the container.
PositionWithAffinity AdjustForEditingBoundary(
    const PositionWithAffinity& position_with_affinity);
PositionWithAffinity AdjustForEditingBoundary(const Position& position);

// Blink's Node::CanStartSelection(): whether a drag of the mouse that begins on
// `node` may select text, by its style and its ancestors'.
bool CanStartSelection(const Node& node);

// The nearest element from `node` up whose box is a block that holds blocks or
// lines, or the body, or null.
const Element* EnclosingBlockFlowElement(const Node& node);

// The nearest element from the anchor of `position` up whose box is not in a
// line, or null. An editable position has none that is not editable.
const Element* EnclosingBlock(const Position& position);
const Element* EnclosingBlock(const PositionInFlatTree& position);

// The direction of the nearest block around the node that holds `position`,
// which is not null.
TextDirection DirectionOfEnclosingBlockOf(const PositionInFlatTree& position);

// The offset of the first place in `node` where a caret may stand, if it is a
// text that shows, and 0 of any other node.
uint32_t CaretMinOffset(const Node& node);

// The next place past or before the offset `current` in `node` that is not in
// a grapheme cluster, for a text, or the next offset for any other node.
uint32_t PreviousGraphemeBoundaryOf(const Node& node, uint32_t current);
uint32_t NextGraphemeBoundaryOf(const Node& node, uint32_t current);

// How far these go in a text.
enum class PositionMoveType : uint8_t {
  kCodeUnit,
  // What Backspace deletes (backspace_boundary.h). Only backwards.
  kBackwardDeletion,
  kGraphemeCluster,
};
// The place of the DOM before `position`, whether a caret may stand there or
// not, or `position` at the start of the tree.
Position PreviousPositionOf(const Position& position,
                            PositionMoveType move_type);
// The one after it, or `position` at the end of the tree.
Position NextPositionOf(const Position& position, PositionMoveType move_type);

// What Backspace deletes of `selection`, which goes back from a caret by a
// character: the parts that the character was put together of go one by one.
SelectionInDomTree NarrowSelectionToBackwardDeletionUnit(
    const SelectionInDomTree& selection);

// The nearest position past or before `position` where a caret may stand
// (visible_units.h), or null.
Position NextCandidate(const Position& position);
PositionInFlatTree NextCandidate(const PositionInFlatTree& position);
Position PreviousCandidate(const Position& position);
PositionInFlatTree PreviousCandidate(const PositionInFlatTree& position);
// The nearest one that does not look the same as `position`, or null. With
// kCanSkipOver, one from an editable position goes past what is not editable in
// the same editing host.
Position NextVisuallyDistinctCandidate(
    const Position& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
PositionInFlatTree NextVisuallyDistinctCandidate(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
Position PreviousVisuallyDistinctCandidate(
    const Position& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
PositionInFlatTree PreviousVisuallyDistinctCandidate(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);

// The nearest editable position in `highest_root` from `position` on or back,
// or null. One outside goes to the root's start or end if the root is on its
// way.
Position FirstEditablePositionAfterPositionInRoot(const Position& position,
                                                  const Node& highest_root);
PositionInFlatTree FirstEditablePositionAfterPositionInRoot(
    const PositionInFlatTree& position,
    const Node& highest_root);
Position LastEditablePositionBeforePositionInRoot(const Position& position,
                                                  const Node& highest_root);
PositionInFlatTree LastEditablePositionBeforePositionInRoot(
    const PositionInFlatTree& position,
    const Node& highest_root);

// What an edit takes for white space: a space, a no-break space, a line feed or
// a tab.
bool IsWhitespace(char16_t character);
// `text` with its white space as spaces and no-break spaces in turn, so that
// each of them shows, and with no-break ones where it starts a paragraph or, if
// `should_emit_nbsp_before_end`, ends.
std::u16string StringWithRebalancedWhitespace(std::u16string_view text,
                                              bool start_is_start_of_paragraph,
                                              bool should_emit_nbsp_before_end);

// Where `position` goes as `node`, which has a parent, is about to be removed:
// to the place of `node` if it is in there, through the shadow trees too, and
// back by one if it is an offset in the parent past `node`.
Position ComputePositionForNodeRemoval(const Position& position,
                                       const Node& node);

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_UTILITIES_H_
