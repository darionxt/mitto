// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
// Copyright (C) 2004, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// Copyright (C) 2015 Google Inc. All rights reserved.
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
//
// Copyright 2025 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// The boxes of a document, and what keeps them as its styles ask for.
//
// An update goes through the elements twice. First StyleEngine brings their
// styles up to date, parents before children, and after each element this
// compares its new style with the one that its box has. A box that stays gets
// the new style at once, which marks it for layout. A node whose boxes have to
// be made anew is marked, and one that has no boxes any more loses them at
// once. Then the marks are followed, and the boxes made. Blink has its own flat
// tree with marks of its own for the first part, which the comparison stands
// for: whatever raised a document's version, an update finds what changed.
//
// Layout is a step after that, which a read of geometry asks for, and only
// lays out what is marked.
//
// Upstream: third_party/blink/renderer/core/css/container_query_evaluator.cc
// Upstream: third_party/blink/renderer/core/css/ordered_scope_tree.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/style_containment_scope.cc
// Upstream: third_party/blink/renderer/core/css/style_engine.cc
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_context.cc
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_utilities.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/dom/text.cc
// Upstream: third_party/blink/renderer/core/html/html_html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc
// Upstream: third_party/blink/renderer/core/layout/adjust_for_absolute_zoom.h
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#ifndef MITTO_DOM_BOX_TREE_H_
#define MITTO_DOM_BOX_TREE_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/layout_tree_builder.h"
#include "mitto/dom/list_item_ordinal.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/style/try_value_flips.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class AnchorEvaluator;
class ComputedStyle;
class CountersAttachmentContext;
class Document;
class Element;
class LayoutObject;
class LayoutView;
struct LogicalSize;
class Node;
struct PhysicalSize;
class PositionTryFallbacks;
struct PositionTryFallback;
class PseudoElement;
enum PseudoId : uint8_t;
class StyleEngine;
class StyleImages;
class Text;

// Not DisplayLockContext::ShouldForceUnlock(): whether an element like
// `element`, which has `style`, can be kept from laying out its children. Of
// the parts of a table, a cell alone can.
bool MaySkipContents(const Element& element, const ComputedStyle& style);
// Whether `style`, that of `element`, does keep its children from being laid
// out: with `content-visibility: hidden`, or with `auto` while nobody sees them
// (DisplayLockContext).
bool HidesContent(const Element& element, const ComputedStyle& style);
// Element::ChildStyleRecalcBlockedByDisplayLock(): whether `element`, which has
// `style`, hides its content and no read has opened it since the last change.
bool KeepsContentShut(const Element& element, const ComputedStyle& style);
// DisplayLockUtilities::LockedInclusiveAncestorPreventingPaint(), after an
// update of the boxes: whether it hides the content of `element`, or of
// something in the flat tree that `element` is in.
bool IsContentHidden(Element& element);
// DisplayLockUtilities::IsInLockedSubtreeCrossingFrames(), after an update of
// the boxes of `element`'s document: whether something that `element` is in, or
// that its frame is in, hides its content. The element itself does not count,
// but that of its frame does.
bool IsInHiddenContentCrossingFrames(Element& element);
// Whether something hides its content in the document of `node`, or in one
// around its frame, as of the last update of their boxes. Without it nothing
// need look for what hides `node`.
bool MayBeInHiddenContent(const Node& node);
// DisplayLockUtilities::LockedAncestorPreventingPaint(), as of the last update
// of the boxes: whether `node` is in hidden content of its document that a read
// has opened. It may have a box, but nothing of it shows. This costs next to
// nothing while nothing is open.
bool IsInOpenHiddenContent(const Node& node);
// DisplayLockUtilities::ShouldIgnoreNodeDueToDisplayLock(): the same for what
// `content-visibility: hidden` hides alone. Nothing scrolls to that, and it
// can't have the focus, both of which have an element with `auto` show its
// contents.
bool IsInOpenContentOfHidden(const Node& node);
// DisplayLockUtilities::LockedAncestorPreventingPaint(), as of the last update
// of the boxes, which has left `element` out of any `display: none`: whether
// something that it is in, or that its pseudo-element `pseudo_id` is in, hides
// its content. A ::backdrop goes when its element does so. This makes no style.
bool WasHiddenByAncestor(Element& element, PseudoId pseudo_id);

class BoxTree final : public cppgc::GarbageCollected<BoxTree> {
 public:
  // DisplayLockContext::ForcedPhase: what a read needs of hidden content.
  enum class ForcedPhase {
    // Its styles and boxes. A layout leaves it out.
    kStyleAndLayoutTree,
    kLayout,
  };

  BoxTree(Document& document, StyleEngine& style_engine);
  BoxTree(const BoxTree&) = delete;
  BoxTree& operator=(const BoxTree&) = delete;
  ~BoxTree();

  void Trace(cppgc::Visitor* visitor) const;

  // The box of the viewport, around the root element's.
  LayoutView& View() const { return *view_; }

  // Document::UpdateStyleAndLayoutTree(): brings styles and boxes up to date.
  // Returns false if they were. What `content-visibility` hides gets none, and
  // loses those that OpenHiddenContentAround() gave it.
  bool Update();
  // Whether something hides its content, as of the last Update().
  bool HasHiddenContent() const { return has_hidden_content_; }
  // Whether a read has opened some of it since then.
  bool HasOpenHiddenContent() const { return !opened_.empty(); }
  // DisplayLockUtilities::ScopedForcedUpdate, after Update(): gives styles to
  // all hidden content that `node` is in, or that it hides itself if
  // `includes_self`. What else is hidden in there stays without. Nothing of it
  // shows for that: see IsContentHidden(). Returns false if there is nothing to
  // do, else RebuildOpenHiddenContent() is to follow, once for all that opens.
  // With `only_auto`, this is for what `auto` skips: it goes no further than to
  // the first element whose `content-visibility: hidden` hides `node`.
  bool OpenHiddenContentAround(const Node& node,
                               bool includes_self,
                               bool only_auto,
                               ForcedPhase phase);
  // Before a layout: shuts what is open for its styles and boxes alone.
  void ShutHiddenContentWithoutLayout();
  // Gives that content its boxes, which need a layout then.
  void RebuildOpenHiddenContent();
  // The next Update() is only for what a frame's snapshots have changed, for
  // which Blink shuts nothing: what is open now is to open again after it.
  void KeepHiddenContentOpen();
  // Opens that, as OpenHiddenContentAround() does, but not what is in content
  // that is hidden since.
  bool OpenKeptHiddenContent();
  // LocalFrameView::UpdateLayout(), after Update(). The viewport has `size`, in
  // layout's pixels. Returns false if nothing had to be laid out.
  bool Layout(const PhysicalSize& size);
  // The page's faces are others, or one of them gives another font: marks the
  // boxes that were laid out with a font which may not be the right one now.
  void FontsDidChange(fonts::FontInvalidationReason reason);
  // StyleEngine::UpdateStyleAndLayoutTreeForSizeContainer(): `container` keeps
  // `size` for its content, in layout's pixels, along `contained_axes`. The
  // styles in it that go by that are made again before they are laid out.
  void UpdateForSizeContainer(Element& container,
                              const LogicalSize& size,
                              LogicalAxes contained_axes);
  // StyleEngine::UpdateStyleAndLayoutTreeForOutOfFlow(): makes the style of a
  // positioned element again, and what goes by it, for a layout that knows its
  // anchors and tries `fallback`, or the style without one for null. Returns
  // false, with no change, if that names no @position-try rule.
  bool UpdateForOutOfFlow(Element& element,
                          const PositionTryFallback* fallback,
                          AnchorEvaluator& anchor_evaluator);
  // The counters of the document may have other values.
  void SetCountersChanged() { counters_changed_ = true; }
  // The last layout of the element's box has chosen the fallback of that
  // `index`, or none for nullopt.
  void SetChosenFallback(Element& element,
                         const PositionTryFallbacks& fallbacks,
                         std::optional<size_t> index);
  // The same for the scroll offsets that the layout has used, or null for none,
  // which counts only for an element that has OutOfFlowData.
  void SetUsedScrollOffsets(
      Element& element,
      const OutOfFlowData::RememberedScrollOffsets* offsets);
  // Whether a layout has used others since UpdateLastSuccessfulFallbacks(), as
  // StyleEngine::MarkAnchorRememberedOffsetsChanged() has it.
  bool HasNewScrollOffsets() const { return has_new_scroll_offsets_; }
  // UpdateLastSuccessfulPositionFallbacksAndAnchorScrollShift(), at the time of
  // the resize observers: both count from now on. Returns whether
  // some box has to be laid out again, as what it had chosen counts no more.
  bool UpdateLastSuccessfulFallbacks();
  // Whether some box had fallbacks to choose from at that time.
  bool HasPositionTryFallbacks() const { return has_position_try_fallbacks_; }
  // Whether, after Update(), some of the images that LoadImages() is to load
  // wait for Layout().
  bool HasImagesThatWait() const;
  // Loads the images that the styles since the last call name, after Update()
  // and the Layout() that the styles go by, if they do.
  void LoadImages();
  // An image of `content` or `list-style-image` has failed whose place
  // something else takes with the next Update().
  void StyleImageFailed();
  bool HasFailedImage() const { return has_failed_image_; }
  // Document::DetachLayoutTree(): takes the boxes off the nodes, after which
  // the document needs another tree. `kind` is kHidden for one that
  // IsInHiddenFrame(), else kForNewPlace.
  void Detach(DetachKind kind);

  // For StyleEngine::UpdateStyles(). `element` has `style` now, and `children`
  // in the flat tree, out of which this takes those that are not to get a
  // style or a box yet: `content-visibility` hides them.
  void DidUpdateStyle(Element& element,
                      const ComputedStyle& style,
                      std::vector<Node*>& children);
  // The same for a pseudo-element that layout has got another style for.
  void DidUpdateStyleOfPseudoElement(PseudoElement& element,
                                     const ComputedStyle& style);
  // `element` is in `display: none`.
  void DidLoseStyle(Element& element);
  // DisplayLockUtilities::ScopedForcedUpdate: for an `element` that an
  // ancestor hid, gives a style to all that is hidden along with it. What has
  // had one keeps it, for transitions, and starts and ends its animations by
  // it, but not those of its pseudo-elements.
  void UpdateStylesInHiddenContent(Element& element);

 private:
  // Takes `style` for `element`, and gives it to its box unless that has to be
  // another one, which this returns.
  bool UpdateOwnStyle(Element& element, const ComputedStyle& style);
  // Keeps the style of what an animation of its own hides for the next one,
  // whose transitions start from it. `style` may be null.
  void SetStyleWithoutBox(const Element& element,
                          PseudoId pseudo_id,
                          const ComputedStyle* style);
  // Element::UpdatePseudoElement(): makes the pseudo-element, updates it or
  // takes it away. `is_shown` is false where the element's content is hidden,
  // and `reattach` tells that the element gets other boxes.
  void UpdatePseudoElement(Element& element,
                           const ComputedStyle& style,
                           PseudoId pseudo_id,
                           bool is_shown,
                           bool reattach);
  // Element::SkipStyleRecalcForContainer(): the size container around
  // `element`, or around its pseudo-element `pseudo_id`, in which Blink makes
  // no style before layout gives it its size. Null for none.
  Element* ContainerToWaitFor(Element& element, PseudoId pseudo_id) const;
  // Whether `element` is a size container which layout has yet to size.
  bool WaitsForSize(const Element& element) const;
  // Loads the fonts of the texts in `box` that still need theirs, but for those
  // in a container in it that waits for its size.
  void LoadFontsIn(LayoutObject& box);
  // Has the images of `style`, which is new, load once it is final.
  // `old_style` is the one before it, or null.
  void AddImages(Element& element,
                 PseudoId pseudo_id,
                 const ComputedStyle* old_style,
                 const ComputedStyle& style);
  // AddImages() of the backdrop of `element`, which come before those of its
  // other pseudo-elements, as in Element::RecalcStyle().
  void AddImagesOfBackdrop(Element& element, const ComputedStyle& style);
  // DetachLayoutTree(), after which no container in `node` has a size, nor has
  // `node`, so the styles that went by one are out of date.
  void DetachWithSizes(Node& node, DetachKind kind = DetachKind::kForGood);
  // Takes the boxes of the nodes that were children of `element` at the last
  // update and are not now, or are hidden now if `has_hidden`.
  void DetachFormerChildren(Element& element,
                            const std::vector<Node*>& children,
                            bool has_hidden);
  // Text::RecalcTextStyle(), where `parent` keeps its box.
  void UpdateStyleOf(Text& text, const Element& parent);
  // Gives the box of `element` another style, and moves it if it goes into the
  // flow or out of it.
  void UpdateStyleOfBox(Element& element,
                        const ComputedStyle& old_style,
                        const ComputedStyle& style);

  // Whether `element`, <html> or <body>, keeps the body's styles from the
  // viewport.
  bool ShouldStopBodyPropagation(const Element& element) const;
  // HTMLHtmlElement::LayoutStyleForElement(): `style` of the root element with
  // the writing mode and the direction of <body>.
  scoped_refptr<const ComputedStyle> LayoutStyleForRoot(
      const ComputedStyle& style) const;
  void PropagateWritingModeAndDirectionToRoot();
  void ViewportDefiningElementDidChange();
  void PropagateStyleToViewport();
  // Whether something around the document keeps scrollbars from its viewport.
  bool ForbidsScrollbars() const;

  // HTMLFieldSetElement::DidRecalcStyle() for those of the last update: a
  // fieldset gets other boxes if a child does, as another legend may be the
  // rendered one then. Only what is in it does if it is `element_in_layout`.
  void ReattachFieldsets(const Element* element_in_layout);
  // OpenHiddenContentAround() for what `element`, whose style is `style`,
  // hides.
  bool OpenContentOf(Element& element,
                     const ComputedStyle& style,
                     ForcedPhase phase);
  // `element_in_layout` is the one whose box is being laid out, if any.
  void Rebuild(const Element* element_in_layout = nullptr);
  // The texts that go by all of the document, after a Rebuild(): those of the
  // markers of lists, of quotes and of counters.
  void UpdateGeneratedTexts();
  // Brings up to date what goes by the styles in `element`, which a layout has
  // changed.
  void DidUpdateStylesInLayout(const Element& element);
  // The rules that the fallbacks name for `element`, in their order, with null
  // for one that is not there or that is no rule.
  std::vector<scoped_refptr<const CssPropertyValueSet>> FindTrySets(
      const Element& element,
      const PositionTryFallbacks& fallbacks) const;
  // StyleEngine::InvalidatePositionTryStyles(): marks the boxes whose fallbacks
  // name rules, as those have changed.
  void InvalidatePositionTry();
  // UpdateLastSuccessfulFallbacks() for one element.
  bool UpdateLastSuccessfulFallback(Element& element);
  // StyleContainmentScope's UpdateQuotesRecursively(): tells the quotes in
  // `element` how many are open before them, where `depth` are before the
  // first, and returns how many are after the last.
  int UpdateQuotes(Element& element, int depth);
  // Gives the markers of the list items in `element`, itself included, the text
  // that `list-style-type` writes.
  void UpdateListMarkers(Element& element,
                         list_item_ordinal::Numbering& numbering);
  // StyleEngine::UpdateCounters(): gives the counters in the document their
  // text, if one may have another than at the last time, or if the document has
  // all its boxes anew. Then the count leaves out the boxes whose content Blink
  // does not attach with them.
  void UpdateCounters(bool is_document_attached);
  // The same for those in `element`, where `context` has what is before it.
  void UpdateCounters(Element& element, CountersAttachmentContext& context);

  const cppgc::Member<Document> document_;
  const cppgc::Member<StyleEngine> style_engine_;
  const cppgc::Member<LayoutView> view_;
  // What each new style goes to from Update() to LoadImages() in a document
  // whose CSS names images, and null else.
  cppgc::Member<StyleImages> style_images_;
  // The container that layout gave a size last, until LoadImages(). So the
  // styles in it are final, but for what is in another one in it.
  cppgc::Member<Element> sized_container_;
  // Whether the styles in it are made again only because queries that ask for
  // its size come to something else. It does not reach into the containers in
  // it then.
  bool did_only_queries_change_ = false;
  // The fieldsets that have had their style since the last Rebuild(), each
  // after those that it is in.
  HeapVector<Element> fieldsets_;
  // The body that the last update saw.
  cppgc::WeakMember<const Element> body_of_root_;
  // The element that UpdateForOutOfFlow() is at, whose box is being laid out.
  cppgc::Member<const Element> positioned_element_;
  // The StyleEngine::Version() that the boxes are of.
  uint64_t version_ = 0;
  // What UpdateStylesInHiddenContent() did last: the StyleEngine::Version() of
  // the styles, and the innermost element that hides them.
  uint64_t hidden_styles_version_ = 0;
  cppgc::WeakMember<const Element> innermost_hiding_element_;
  // Those that OpenHiddenContentAround() has opened since the last Update().
  HeapVector<Element> opened_;
  bool has_opened_without_layout_ = false;
  // KeepHiddenContentOpen(), in the same order: what is around comes first.
  HeapValueVector<cppgc::Member<Element>> kept_open_;
  bool has_hidden_content_ = false;
  // Whether LoadFontsIn() left texts out, until the end of the layout.
  bool do_texts_wait_ = false;
  // Whether every box is marked for its font since the last layout.
  bool are_fonts_marked_ = false;
  bool has_position_try_fallbacks_ = false;
  bool has_new_scroll_offsets_ = false;
  // The tactics of position-try-fallbacks as declarations.
  TryValueFlips try_value_flips_;
  // Whether some element was a list item at the last update.
  bool has_list_items_ = false;
  // Whether some `content` had a quote at the last update.
  bool has_quotes_ = false;
  bool has_failed_image_ = false;
  // Whether counters may have other values than those that were written, by
  // what Blink goes by: the styles of elements and new counters. So a list item
  // that comes or goes does not change the others' texts.
  bool counters_changed_ = false;
};

// Whether an element around `element` keeps it from having a box, whatever its
// own style is: with `content-visibility`, or as one that lays out no children,
// such as <canvas> or a table's column. Its styles are up to date.
//
// A closed <details> and `hidden=until-found` do not count. Chrome lays out
// what they hide about a second after a page's load, once its browser asks for
// the page's content (AIPageContentAgent::ContentBuilder::Build()), which opens
// each display lock that find-in-page can open.
bool IsInHiddenContent(const Element& element);

// Element::SkipStyleRecalcForContainer(), for the new box of `element`: whether
// what is in it waits for the size that layout gives it.
bool HasContentThatWaits(const Element& element, const LayoutObject& box);

}  // namespace mitto

#endif  // MITTO_DOM_BOX_TREE_H_
