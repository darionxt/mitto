// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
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
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the mouse does to the elements of a document, as Blink's Document has
// it: the element that it hovers, the one that a button of it is down on, those
// around them that `:hover` and `:active` match with them, and where both go
// from an element that leaves the document.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc

#include <cstddef>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/function_ref.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/machine_cursor.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

bool IsAreaDisplayNone() {
  const bindings::RuntimeFeatureSet* const features =
      bindings::PerIsolateData::FeaturesOf(v8::Isolate::GetCurrent());
  return !features ||
         features->IsEnabled(
             bindings::RuntimeFeature::kHTMLAreaElementDisplayNone);
}

Element* SkipDisplayNoneAncestors(Element* element) {
  for (; element; element = element->FlatTreeParentElement()) {
    if (element->GetLayoutObject() ||
        layout_tree_builder_traversal::HasDisplayContentsStyle(*element)) {
      return element;
    }
    // <area> is display:none by default, in which case it has no box of its
    // own, but it is painted as part of the <img> that uses its <map>, and hit
    // testing resolves image map hits to it, so it can be hovered/activated
    // like a rendered element.
    if (element->HasHTMLTagName(u"area") && IsAreaDisplayNone()) {
      return element;
    }
  }
  return nullptr;
}

// The element that has the state of `element`, or null for none. A
// pseudo-element has no state of its own that a page could see, but those
// around it have it too. A backdrop is in the top layer itself, where the state
// ends.
Element* ElementWithUserActionOf(Element* element) {
  return element && element->GetPseudoId() != kPseudoIdBackdrop
             ? static_cast<Element*>(
                   &event_handling_util::OriginatingNodeOf(*element))
             : nullptr;
}

// InclusiveAncestorsForActiveOrHover(). The tree holds them all.
std::vector<Element*> InclusiveAncestorsForActiveOrHover(Element* element) {
  CPPGC_PLUGIN_IGNORE("The tree holds them.")
  std::vector<Element*> chain;
  for (; element; element = element->UserActionElementParent()) {
    chain.push_back(element);
  }
  return chain;
}

}  // namespace

void Document::HoveredElementDetached(Element& element) {
  if (&element != hover_element_.Get()) {
    return;
  }
  hover_element_ = SkipDisplayNoneAncestors(&element);
  // If the mouse cursor is not visible, do not clear existing hover effects on
  // the ancestors of `element` and do not invoke new hover effects on any other
  // element.
  const Frame* const frame = GetFrame();
  if (event_handler_ && frame && machine_cursor::IsVisibleTo(*frame)) {
    event_handler_->ScheduleHoverStateUpdate();
  }
}

void Document::ActiveChainNodeDetached(Element& element) {
  if (&element == active_element_.Get()) {
    active_element_ = SkipDisplayNoneAncestors(&element);
  }
}

void Document::UpdateHoverActiveState(const HitTestRequest& request,
                                      Element* inner_element) {
  Element* const element = ElementWithUserActionOf(inner_element);
  UpdateActiveState(request.Active(), /*update_active_chain=*/!request.Move(),
                    element);
  UpdateHoverState(element);
}

void Document::ClearHoverAndActive() {
  UpdateActiveState(/*is_active=*/false, /*update_active_chain=*/false,
                    nullptr);
  UpdateHoverState(nullptr);
}

void Document::UpdateActiveState(bool is_active,
                                 bool update_active_chain,
                                 Element* new_active_element) {
  Element* const old_active_element = active_element_.Get();
  if (old_active_element && !is_active) {
    // The oldActiveElement layoutObject is null, dropped on :active by setting
    // display: none, for instance. We still need to clear the ActiveChain as
    // the mouse is released.
    for (Element* const element :
         InclusiveAncestorsForActiveOrHover(old_active_element)) {
      element->SetActive(false);
      element->SetInActiveChain(false);
    }
    active_element_ = nullptr;
  } else if (!old_active_element && new_active_element && is_active) {
    // We are setting the :active chain and freezing it. If future moves
    // happen, they will need to reference this chain.
    for (Element* const element :
         InclusiveAncestorsForActiveOrHover(new_active_element)) {
      element->SetInActiveChain(true);
    }
    active_element_ = new_active_element;
  }

  // If the mouse has just been pressed, set :active on the chain. Those (and
  // only those) nodes should remain :active until the mouse is released.
  const bool allow_active_changes = !old_active_element && active_element_;
  if (!allow_active_changes) {
    return;
  }

  DCHECK(is_active);

  // Now set the active state for our new object up to the root.  If the mouse
  // is down and if this is a mouse move event, we want to restrict changes in
  // :active to only apply to elements that are in the :active chain that we
  // froze at the time the mouse went down.
  for (Element* const element : InclusiveAncestorsForActiveOrHover(
           SkipDisplayNoneAncestors(new_active_element))) {
    if (update_active_chain || element->InActiveChain()) {
      element->SetActive(true);
    }
  }
}

void Document::UpdateHoverState(Element* inner_element_in_document) {
  Element* const old_hover_element = hover_element_.Get();

  // The passed in innerElement may not be a result of a hit test for the
  // current up-to-date flat/layout tree. That means the element may be
  // display:none at this point. Skip up the ancestor chain until we reach an
  // element with a layoutObject or a display:contents element.
  Element* const new_hover_element =
      SkipDisplayNoneAncestors(inner_element_in_document);

  if (old_hover_element == new_hover_element) {
    return;
  }

  // Update our current hover element.
  hover_element_ = new_hover_element;

  CPPGC_PLUGIN_IGNORE("The tree holds them.")
  std::vector<Element*> elements_to_remove_from_chain;
  if (old_hover_element && old_hover_element->IsConnected()) {
    elements_to_remove_from_chain =
        InclusiveAncestorsForActiveOrHover(old_hover_element);
  }

  // Now set the hover state for our new object up to the root.
  CPPGC_PLUGIN_IGNORE("The tree holds them.")
  const std::vector<Element*> elements_to_add_to_chain =
      InclusiveAncestorsForActiveOrHover(new_hover_element);

  // The old hover path only needs to be cleared up to (and not including) the
  // common ancestor.
  //
  // No need to notify elements that aren't changing because they're in both
  // chains.  Find the index that starts the part of chains where they're the
  // same.
  const size_t remove_size = elements_to_remove_from_chain.size();
  const size_t add_size = elements_to_add_to_chain.size();
  size_t remove_index = remove_size > add_size ? remove_size - add_size : 0;
  size_t add_index = add_size > remove_size ? add_size - remove_size : 0;
  while (add_index < add_size && elements_to_remove_from_chain[remove_index] !=
                                     elements_to_add_to_chain[add_index]) {
    ++add_index;
    ++remove_index;
  }

  for (Element* const element :
       base::span(elements_to_remove_from_chain).first(remove_index)) {
    element->SetHovered(false);
  }
  for (Element* const element :
       base::span(elements_to_add_to_chain).first(add_index)) {
    element->SetHovered(true);
  }
  // It may be one that stays, such as a control that its label took it from.
  if (add_index == 0 && new_hover_element) {
    new_hover_element->SetHovered(true);
  }
}

void Document::ChangeIsInTopLayer(const Element& element,
                                  base::FunctionRef<void()> change) {
  // The hover of what is in the element ends at it in the top layer, and goes
  // on to the elements around it otherwise, and so does :active.
  Element* const hover_element =
      element.IsHovered() ? hover_element_.Get() : nullptr;
  Element* const active_element =
      element.IsActive() ? active_element_.Get() : nullptr;
  if (hover_element) {
    UpdateHoverState(nullptr);
  }
  if (active_element) {
    UpdateActiveState(/*is_active=*/false, /*update_active_chain=*/false,
                      nullptr);
  }
  change();
  if (active_element) {
    UpdateActiveState(/*is_active=*/true, /*update_active_chain=*/true,
                      active_element);
  }
  if (hover_element) {
    UpdateHoverState(hover_element);
  }
}

void Document::MarkHoverStateDirty() {
  Frame* const frame = GetFrame();
  Document* const root_document =
      frame ? event_handling_util::DocumentOf(
                  event_handling_util::LocalRootOf(*frame))
            : nullptr;
  // Without a handler, the mouse was never over the page.
  if (EventHandler* const event_handler =
          root_document ? root_document->ExistingEventHandler() : nullptr) {
    event_handler->MarkHoverStateDirty();
  }
}

}  // namespace mitto
