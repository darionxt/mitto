// Copyright 2022 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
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
// Copyright (C) 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/dom/focusgroup_flags.h
// Upstream: third_party/blink/renderer/core/dom/focusgroup_flags.cc
// Upstream: third_party/blink/renderer/core/page/focusgroup_controller_utils.h
// Upstream: third_party/blink/renderer/core/page/focusgroup_controller.cc
// Upstream: third_party/blink/renderer/core/page/focusgroup_controller_utils.cc
// Upstream: third_party/blink/renderer/core/dom/focusgroup_dom_token_list.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_owner_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_select_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.cc
// Upstream: third_party/blink/renderer/core/html/media/html_media_element.cc

#include "mitto/dom/focusgroup.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/reading_flow.h"
#include "mitto/dom/window.h"
#include "mitto/page_messages.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"

namespace mitto::focusgroup {

namespace {

// "nowrap" takes wrapping away rather than adding it, and so has no flag.
constexpr std::u16string_view kNowrapToken = u"nowrap";

struct FlagMapping {
  std::u16string_view token;
  FocusgroupFlags flag;
};

struct BehaviorMapping {
  std::u16string_view token;
  FocusgroupBehavior behavior;
  FocusgroupFlags default_flags;
};

constexpr BehaviorMapping kBehaviorMap[] = {
    {u"toolbar", FocusgroupBehavior::kToolbar, FocusgroupFlags::kInline},
    {u"tablist", FocusgroupBehavior::kTablist,
     FocusgroupFlags::kInline | FocusgroupFlags::kWrapInline},
    {u"radiogroup", FocusgroupBehavior::kRadiogroup,
     FocusgroupFlags::kWrapInline | FocusgroupFlags::kWrapBlock},
    {u"listbox", FocusgroupBehavior::kListbox, FocusgroupFlags::kBlock},
    {u"menu", FocusgroupBehavior::kMenu,
     FocusgroupFlags::kBlock | FocusgroupFlags::kWrapBlock},
    {u"menubar", FocusgroupBehavior::kMenubar,
     FocusgroupFlags::kInline | FocusgroupFlags::kWrapInline},
    {u"feed", FocusgroupBehavior::kFeed,
     FocusgroupFlags::kBlock | FocusgroupFlags::kItemControls},
    {u"grid", FocusgroupBehavior::kGrid, FocusgroupFlags::kItemControls},
    {u"none", FocusgroupBehavior::kOptOut, FocusgroupFlags::kNone},
};

constexpr FlagMapping kModifierMap[] = {
    {u"inline", FocusgroupFlags::kInline},
    {u"block", FocusgroupFlags::kBlock},
    {u"wrap", FocusgroupFlags::kWrapInline | FocusgroupFlags::kWrapBlock},
    {u"rowwrap", FocusgroupFlags::kWrapInline},
    {u"colwrap", FocusgroupFlags::kWrapBlock},
    {u"flow", FocusgroupFlags::kRowFlow | FocusgroupFlags::kColFlow},
    {u"rowflow", FocusgroupFlags::kRowFlow},
    {u"colflow", FocusgroupFlags::kColFlow},
    {u"nomemory", FocusgroupFlags::kNoMemory},
    {u"itemcontrols", FocusgroupFlags::kItemControls},
    {u"manual", FocusgroupFlags::kManual},
};

// Whether a modifier means anything only to a grid, of FocusgroupV2: a flow,
// a wrap along one axis, or manual.
bool IsGridOnlyFlag(FocusgroupFlags flag) {
  const bool any_flow =
      flag & (FocusgroupFlags::kRowFlow | FocusgroupFlags::kColFlow);
  const bool wrap_inline = flag & FocusgroupFlags::kWrapInline;
  const bool wrap_block = flag & FocusgroupFlags::kWrapBlock;
  return any_flow || wrap_inline != wrap_block ||
         flag & FocusgroupFlags::kManual;
}

// ValidBehaviorTokenListString() and ValidTokenListString() with
// FocusgroupV2 off: the behaviours but grid, feed and none, and the
// modifiers but the grid's and itemcontrols, with nowrap.
constexpr char kValidBehaviorTokens[] =
    "toolbar, tablist, radiogroup, listbox, menu, menubar";
constexpr char kValidTokens[] = "inline, block, wrap, nomemory, nowrap";

FocusgroupFlags FocusgroupFlagFromString(std::u16string_view token) {
  for (const FlagMapping& mapping : kModifierMap) {
    if (token == mapping.token) {
      return mapping.flag;
    }
  }
  return FocusgroupFlags::kNone;
}

FocusgroupBehavior FocusgroupBehaviorFromString(std::u16string_view token) {
  for (const BehaviorMapping& mapping : kBehaviorMap) {
    if (token == mapping.token) {
      return mapping.behavior;
    }
  }
  return FocusgroupBehavior::kNoBehavior;
}

// SpaceSplitString: the tokens in order, each once.
std::vector<std::u16string> SplitTokens(std::u16string_view input) {
  std::vector<std::u16string> tokens;
  size_t start = 0;
  while (start < input.size()) {
    while (start < input.size() && IsHTMLSpace(input[start])) {
      ++start;
    }
    size_t end = start;
    while (end < input.size() && !IsHTMLSpace(input[end])) {
      ++end;
    }
    if (end > start) {
      std::u16string token(input.substr(start, end - start));
      if (!std::ranges::contains(tokens, token)) {
        tokens.push_back(std::move(token));
      }
    }
    start = end;
  }
  return tokens;
}

// Document::AddConsoleMessage(): nothing for a document of no window.
void AddConsoleMessage(const Element& element,
                       ConsoleLevel level,
                       std::string text) {
  if (Window* const window = element.GetDocument().DefaultView()) {
    window->AddConsoleMessage(level, std::move(text));
  }
}

bool HasExplicitOptOut(const Element* element) {
  return element &&
         element->GetFocusgroupData().behavior == FocusgroupBehavior::kOptOut;
}

bool IsFocusgroupStart(const Element& element) {
  return element.FindAttribute(u"focusgroupstart") != nullptr;
}

bool IsFocusedElementInDocument(const Element& element) {
  return element.GetDocument().FocusedElement() == &element;
}

// FlatTreeTraversal::IsDescendantOf() and IsInclusiveDescendantOf().
bool IsFlatTreeInclusiveDescendantOf(const Element& element,
                                     const Element& ancestor) {
  for (const Node* node = &element; node; node = node->FlatTreeParent()) {
    if (node == &ancestor) {
      return true;
    }
  }
  return false;
}

bool IsFlatTreeDescendantOf(const Element& element, const Element& ancestor) {
  return &element != &ancestor &&
         IsFlatTreeInclusiveDescendantOf(element, ancestor);
}

// Whether the element is the root of a subtree that focusgroup="none" takes
// out of the group around it, or one in the top layer that is no group of
// its own.
bool IsExcludedSubtreeRoot(const Element* element) {
  if (!element) {
    return false;
  }
  if (HasExplicitOptOut(element)) {
    return true;
  }
  return pseudo_class_state::IsInTopLayer(*element) &&
         !IsActualFocusgroup(element->GetFocusgroupData());
}

// Whether the element is out of the groups around it: in the top layer, even
// as a group of its own, or in an excluded subtree.
bool IsExcludedFromAncestorFocusgroup(const Element* element) {
  if (!element) {
    return false;
  }
  if (pseudo_class_state::IsInTopLayer(*element)) {
    return true;
  }
  return FindExcludedSubtreeRoot(element) != nullptr;
}

const Element* FindDirectionalKeyHandlerRootForAxes(
    const Element* element,
    const Element* focusgroup_owner,
    FocusgroupFlags axes) {
  for (const Element* current = element; current && current != focusgroup_owner;
       current = current->FlatTreeParentElement()) {
    if (NativeArrowKeyAxes(*current) & axes) {
      return current;
    }
  }
  return nullptr;
}

const Element* GetDirectionalKeyHandlerRoot(const Element* element) {
  if (!element) {
    return nullptr;
  }
  const Element* const owner = FindFocusgroupOwner(element);
  if (!owner) {
    return nullptr;
  }
  const FocusgroupData owner_data = owner->GetFocusgroupData();
  if (!IsActualFocusgroup(owner_data)) {
    return nullptr;
  }
  constexpr FocusgroupFlags kAxes =
      FocusgroupFlags::kInline | FocusgroupFlags::kBlock;
  const FocusgroupFlags flags = owner_data.flags & kAxes;
  return FindDirectionalKeyHandlerRootForAxes(element, owner,
                                              flags ? flags : kAxes);
}

// FocusgroupControllerUtils::NextElement() and PreviousElement() in the flat
// tree.
Element* NextElement(const Element& current, bool skip_subtree) {
  for (Node* node = skip_subtree ? FlatTreeNextSkippingChildren(current)
                                 : FlatTreeNext(current);
       node; node = FlatTreeNext(*node)) {
    if (node->IsElementNode()) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

Element* PreviousElement(const Element& current, bool skip_subtree) {
  for (Node* node = skip_subtree ? FlatTreePreviousAbsoluteSibling(current)
                                 : FlatTreePrevious(current);
       node; node = FlatTreePrevious(*node)) {
    if (node->IsElementNode()) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

// Walks the flat tree, with the children of each `reading-flow` container that
// it meets in the container's order.
class FocusgroupVisualOrderTraversalContext {
  STACK_ALLOCATED();

 public:
  Element* NextInDirection(const Element& current,
                           bool forward,
                           bool skip_subtree) {
    return forward ? Next(current, skip_subtree)
                   : Previous(current, skip_subtree);
  }

 private:
  Element* Next(const Element& current, bool skip_subtree) {
    VisitReadingFlowContainerIfNeeded(current);
    const auto it = reading_flow_next_elements_.find(&current);
    return it != reading_flow_next_elements_.end()
               ? it->second
               : NextElement(current, skip_subtree);
  }

  Element* Previous(const Element& current, bool skip_subtree) {
    VisitReadingFlowContainerIfNeeded(current);
    const auto it = reading_flow_previous_elements_.find(&current);
    Element* const previous = it != reading_flow_previous_elements_.end()
                                  ? it->second
                                  : PreviousElement(current, skip_subtree);
    // It may be in a container that the walk has not met, whose order may
    // change what comes before `current`.
    if (previous) {
      VisitReadingFlowContainerIfNeeded(*previous);
    }
    const auto it_after_visit = reading_flow_previous_elements_.find(&current);
    return it_after_visit != reading_flow_previous_elements_.end()
               ? it_after_visit->second
               : previous;
  }

  void VisitReadingFlowContainerIfNeeded(const Element& element) {
    const Node* const container = ReadingFlowContainerOrDisplayContents(
        &element, /*get_closest_ancestor=*/true);
    if (container && container->IsElementNode() &&
        reading_flow_elements_.insert(container).second) {
      AddReadingFlowOf(static_cast<const Element&>(*container));
    }
  }

  // Puts the children of `container` between it and what comes after it, which
  // another container may have set.
  void AddReadingFlowOf(const Element& container) {
    const auto it = reading_flow_next_elements_.find(&container);
    Element* const after_container =
        it != reading_flow_next_elements_.end()
            ? it->second
            : NextElement(container, /*skip_subtree=*/true);
    Element* previous = const_cast<Element*>(&container);
    for (Element* const child : ReadingFlowChildren(container)) {
      reading_flow_previous_elements_[child] = previous;
      reading_flow_next_elements_[previous] = child;
      previous = child;
    }
    reading_flow_next_elements_[previous] = after_container;
    if (after_container) {
      reading_flow_previous_elements_[after_container] = previous;
    }
  }

  // The containers whose order the maps have, and what comes after and before
  // each element in it, null at the ends.
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  std::unordered_set<const Node*> reading_flow_elements_;
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  std::unordered_map<const Element*, Element*> reading_flow_next_elements_;
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  std::unordered_map<const Element*, Element*> reading_flow_previous_elements_;
};

bool ContainsKeyboardFocusableContent(const Element& element) {
  if (element.IsKeyboardFocusable()) {
    return true;
  }
  for (Node* node = FlatTreeNext(element, &element); node;
       node = FlatTreeNext(*node, &element)) {
    if (node->IsElementNode() &&
        static_cast<Element*>(node)->IsKeyboardFocusable()) {
      return true;
    }
  }
  return false;
}

bool ContainsFocusedElement(const Element& element) {
  const Element* const focused = element.GetDocument().FocusedElement();
  return focused && IsFlatTreeInclusiveDescendantOf(*focused, element);
}

// The next or previous item of the segment that `item` is in, which a nested
// group or an excluded subtree that holds something focusable, or the edge of
// the group, ends.
const Element* NextFocusgroupItemInSegmentInDirection(const Element& item,
                                                      const Element& owner,
                                                      bool forward) {
  FocusgroupVisualOrderTraversalContext traversal_context;
  const Element* element =
      traversal_context.NextInDirection(item, forward, /*skip_subtree=*/false);
  while (element && IsFlatTreeDescendantOf(*element, owner)) {
    const Element* opted_out_subtree_root = nullptr;
    const Element* nested_focusgroup_owner = nullptr;
    if (!forward) {
      // Going back, the element may be deep in an excluded subtree.
      opted_out_subtree_root = FindExcludedSubtreeRoot(element);
      if (!opted_out_subtree_root &&
          pseudo_class_state::IsInTopLayer(*element)) {
        opted_out_subtree_root = element;
      }
      nested_focusgroup_owner = FindFocusgroupOwner(element);
      if (nested_focusgroup_owner == &owner) {
        nested_focusgroup_owner = nullptr;
      }
    } else if (IsExcludedSubtreeRoot(element) ||
               pseudo_class_state::IsInTopLayer(*element)) {
      opted_out_subtree_root = element;
    } else if (IsActualFocusgroup(element->GetFocusgroupData())) {
      nested_focusgroup_owner = element;
    }
    if (nested_focusgroup_owner) {
      if (ContainsKeyboardFocusableContent(*nested_focusgroup_owner)) {
        return nullptr;
      }
      element = traversal_context.NextInDirection(
          *nested_focusgroup_owner, forward, /*skip_subtree=*/true);
      continue;
    }
    if (opted_out_subtree_root) {
      // The element that has the focus always ends the segment, so that Tab
      // can leave it.
      if (ContainsFocusedElement(*opted_out_subtree_root) ||
          ContainsKeyboardFocusableContent(*opted_out_subtree_root)) {
        return nullptr;
      }
      element = traversal_context.NextInDirection(
          *opted_out_subtree_root, forward, /*skip_subtree=*/true);
      continue;
    }
    // An item that has the focus without the keyboard counts too, for the
    // entry's search.
    if (element->IsKeyboardFocusable() ||
        IsFocusedElementInDocument(*element)) {
      return element;
    }
    element = traversal_context.NextInDirection(*element, forward,
                                                /*skip_subtree=*/false);
  }
  return nullptr;
}

const Element* GetEntryElementForFocusgroupSegment(const Element& item,
                                                   const Element& owner) {
  const Element* const first_item_in_segment =
      FocusgroupItemInSegment(item, ItemPosition::kFirst);
  if (!first_item_in_segment) {
    return nullptr;
  }
  return GetEntryElementForFocusgroupSegmentFromFirst(*first_item_in_segment,
                                                      owner);
}

}  // namespace

FocusgroupData ParseFocusgroup(const Element& element,
                               std::u16string_view input) {
  const auto warn = [&element](std::string text) {
    AddConsoleMessage(element, ConsoleLevel::kWarning, std::move(text));
  };
  const auto error = [&element](std::string text) {
    AddConsoleMessage(element, ConsoleLevel::kError, std::move(text));
  };
  const std::string first_token_error_message =
      base::StrCat({"focusgroup requires a recognized behavior token (",
                    kValidBehaviorTokens, ")."});

  const std::vector<std::u16string> tokens =
      SplitTokens(base::ToLowerASCII(input));
  if (tokens.empty()) {
    error(first_token_error_message);
    return {};
  }
  // "none" anywhere opts out, whatever else the value has.
  for (const std::u16string& token : tokens) {
    if (FocusgroupBehaviorFromString(token) == FocusgroupBehavior::kOptOut) {
      return {FocusgroupBehavior::kOptOut, FocusgroupFlags::kNone};
    }
  }

  // The first behaviour that FocusgroupV2's being off leaves.
  FocusgroupData data;
  size_t behavior_index = tokens.size();
  for (size_t i = 0; i < tokens.size(); ++i) {
    const FocusgroupBehavior behavior = FocusgroupBehaviorFromString(tokens[i]);
    if (behavior == FocusgroupBehavior::kFeed) {
      continue;
    }
    if (behavior != FocusgroupBehavior::kNoBehavior) {
      data.behavior = behavior;
      behavior_index = i;
      break;
    }
  }
  if (data.behavior == FocusgroupBehavior::kNoBehavior) {
    error(first_token_error_message);
    return {};
  }
  if (data.behavior == FocusgroupBehavior::kGrid) {
    error("Focusgroup behavior 'grid' requires Focusgroup V2.");
    return {};
  }

  bool has_inline = false;
  bool has_block = false;
  bool has_wrap = false;
  bool has_no_memory = false;
  bool has_nowrap = false;
  std::vector<std::string> invalid_tokens;
  for (size_t i = 0; i < tokens.size(); ++i) {
    if (i == behavior_index) {
      continue;
    }
    const std::u16string& token = tokens[i];
    if (token == kNowrapToken) {
      has_nowrap = true;
      continue;
    }
    // Only the first behaviour counts, and the others are unrecognized.
    if (FocusgroupBehaviorFromString(token) !=
        FocusgroupBehavior::kNoBehavior) {
      invalid_tokens.push_back(base::UTF16ToUTF8(token));
      continue;
    }
    FocusgroupFlags flag = FocusgroupFlagFromString(token);
    if (flag == FocusgroupFlags::kItemControls) {
      flag = FocusgroupFlags::kNone;
    }
    // A grid's modifier is ignored, with a warning of its own.
    if (IsGridOnlyFlag(flag)) {
      warn(base::StrCat({"focusgroup attribute value '",
                         base::UTF16ToUTF8(token),
                         "' ignored because grid focusgroups are disabled."}));
      continue;
    }
    if (flag == FocusgroupFlags::kNone) {
      invalid_tokens.push_back(base::UTF16ToUTF8(token));
      continue;
    }
    if (flag & FocusgroupFlags::kNoMemory) {
      has_no_memory = true;
    } else if (flag & FocusgroupFlags::kInline) {
      has_inline = true;
    } else if (flag & FocusgroupFlags::kBlock) {
      has_block = true;
    } else {
      has_wrap = true;
    }
  }
  if (!invalid_tokens.empty()) {
    warn(base::StrCat({"Unrecognized focusgroup attribute values encountered: ",
                       base::JoinString(invalid_tokens, ", "),
                       ". Valid tokens are: ", kValidTokens, "."}));
  }
  if (has_no_memory) {
    data.flags |= FocusgroupFlags::kNoMemory;
  }

  const BehaviorMapping* const current_behavior = std::ranges::find_if(
      kBehaviorMap, [&data](const BehaviorMapping& mapping) {
        return mapping.behavior == data.behavior;
      });
  if (has_wrap && has_nowrap) {
    error(
        "Specifying both 'wrap' and 'nowrap' is an author error; both are "
        "ignored.");
    has_wrap = false;
    has_nowrap = false;
  }
  constexpr FocusgroupFlags kAxisMask =
      FocusgroupFlags::kInline | FocusgroupFlags::kBlock;
  if (has_inline && has_block &&
      !(current_behavior->default_flags & kAxisMask)) {
    warn(
        "Focusgroup attribute values 'inline' and 'block' used together "
        "are redundant (this is the default behavior for linear focusgroups) "
        "and can be omitted.");
  }

  // The axes: the author's, else the behaviour's, else both.
  if (has_inline || has_block) {
    if (has_inline) {
      data.flags |= FocusgroupFlags::kInline;
    }
    if (has_block) {
      data.flags |= FocusgroupFlags::kBlock;
    }
  } else if (current_behavior->default_flags & kAxisMask) {
    data.flags |= current_behavior->default_flags & kAxisMask;
  } else {
    data.flags |= kAxisMask;
  }
  // Wrapping along those axes: none for nowrap, else for wrap or the
  // behaviour's default.
  if (!has_nowrap && (has_wrap || current_behavior->default_flags &
                                      (FocusgroupFlags::kWrapInline |
                                       FocusgroupFlags::kWrapBlock))) {
    if (data.flags & FocusgroupFlags::kInline) {
      data.flags |= FocusgroupFlags::kWrapInline;
    }
    if (data.flags & FocusgroupFlags::kBlock) {
      data.flags |= FocusgroupFlags::kWrapBlock;
    }
  }
  return data;
}

bool IsActualFocusgroup(const FocusgroupData& data) {
  return data.behavior != FocusgroupBehavior::kNoBehavior &&
         data.behavior != FocusgroupBehavior::kOptOut;
}

bool IsValidFocusgroupToken(std::u16string_view token) {
  for (const BehaviorMapping& mapping : kBehaviorMap) {
    if (token == mapping.token) {
      return mapping.behavior != FocusgroupBehavior::kGrid &&
             mapping.behavior != FocusgroupBehavior::kFeed;
    }
  }
  for (const FlagMapping& mapping : kModifierMap) {
    if (token == mapping.token) {
      return !IsGridOnlyFlag(mapping.flag) &&
             mapping.flag != FocusgroupFlags::kItemControls;
    }
  }
  return token == kNowrapToken;
}

Element* FindFocusgroupOwner(const Element* element) {
  for (Element* ancestor = element->FlatTreeParentElement(); ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    if (HasExplicitOptOut(ancestor)) {
      return nullptr;
    }
    if (IsActualFocusgroup(ancestor->GetFocusgroupData())) {
      return ancestor;
    }
  }
  return nullptr;
}

Element* GetFocusgroupOwnerOfItem(const Element* element) {
  if (!element || !element->IsFocusable() ||
      IsExcludedFromAncestorFocusgroup(element)) {
    return nullptr;
  }
  return FindFocusgroupOwner(element);
}

FocusgroupFlags NativeArrowKeyAxes(const Element& element) {
  constexpr FocusgroupFlags kBothAxes =
      FocusgroupFlags::kInline | FocusgroupFlags::kBlock;
  if (element.IsHTMLElement()) {
    if (element.HasHTMLTagName(u"textarea") ||
        element.HasHTMLTagName(u"select") ||
        element.HasHTMLTagName(u"iframe") || element.HasHTMLTagName(u"frame") ||
        element.HasHTMLTagName(u"object") || element.HasHTMLTagName(u"embed")) {
      return kBothAxes;
    }
    if (element.HasHTMLTagName(u"input")) {
      const InputType& type =
          static_cast<const HTMLInputElement&>(element).GetInputType();
      if (type.IsTextFieldInputType() || type.IsSteppable() ||
          type.type() == InputType::Type::kRadio) {
        return kBothAxes;
      }
    }
    // A media element shows its controls by its controls attribute, as no
    // document of a Page is a media document.
    if ((element.HasHTMLTagName(u"audio") ||
         element.HasHTMLTagName(u"video")) &&
        element.FindAttribute(u"controls")) {
      return kBothAxes;
    }
    if (static_cast<const HTMLElement&>(element)
            .IsContentEditableForBinding()) {
      return kBothAxes;
    }
  }
  // A focusable scroller, along each axis it scrolls.
  FocusgroupFlags axes = FocusgroupFlags::kNone;
  if (element.IsFocusable()) {
    if (const ComputedStyle* const style = element.GetComputedStyle()) {
      if (style->ScrollsOverflowX()) {
        axes |= FocusgroupFlags::kInline;
      }
      if (style->ScrollsOverflowY()) {
        axes |= FocusgroupFlags::kBlock;
      }
    }
  }
  return axes;
}

const Element* GetDirectionalKeyHandlerRootForFocusedElement(
    const Document& document) {
  return GetDirectionalKeyHandlerRoot(document.FocusedElement());
}

const Element* FocusgroupItemInSegment(const Element& item,
                                       ItemPosition position) {
  const Element* const owner = FindFocusgroupOwner(&item);
  if (!owner || !item.IsKeyboardFocusable()) {
    return nullptr;
  }
  // The edge of the segment, back for the first and on for the last.
  const bool forward = position == ItemPosition::kLast;
  const Element* result = &item;
  for (const Element* next =
           NextFocusgroupItemInSegmentInDirection(item, *owner, forward);
       next;
       next = NextFocusgroupItemInSegmentInDirection(*next, *owner, forward)) {
    result = next;
  }
  return result;
}

const Element* GetEntryElementForFocusgroupSegmentFromFirst(
    const Element& first_item_in_segment,
    const Element& owner) {
  const Element* const memory_item = owner.GetFocusgroupLastFocused();
  const Element* entry_priority_item = nullptr;
  const Element* first_item = nullptr;
  bool memory_item_in_segment = false;
  for (const Element* item_in_segment = &first_item_in_segment; item_in_segment;
       item_in_segment = NextFocusgroupItemInSegmentInDirection(
           *item_in_segment, owner, /*forward=*/true)) {
    // Only one item of a segment is in the sequential order, and one that
    // has the focus is it, even one that uses the arrow keys itself.
    if (IsFocusedElementInDocument(*item_in_segment)) {
      return item_in_segment;
    }
    // The item that the group remembers wins, once no other has the focus.
    if (memory_item && item_in_segment == memory_item) {
      memory_item_in_segment = true;
      continue;
    }
    if (!entry_priority_item && IsFocusgroupStart(*item_in_segment)) {
      entry_priority_item = item_in_segment;
    }
    if (!first_item) {
      first_item = item_in_segment;
    }
  }
  if (memory_item_in_segment) {
    return memory_item;
  }
  return entry_priority_item ? entry_priority_item : first_item;
}

bool IsEntryElementForFocusgroupSegment(const Element& item,
                                        const Element& owner) {
  if (GetFocusgroupOwnerOfItem(&item) != &owner) {
    return false;
  }
  return &item == GetEntryElementForFocusgroupSegment(item, owner);
}

bool IsNonEntryFocusgroupScopeOwner(const Element& element) {
  const Element* const owner = GetFocusgroupOwnerOfItem(&element);
  return owner && !IsEntryElementForFocusgroupSegment(element, *owner);
}

const Element* FindExcludedSubtreeRoot(const Element* element) {
  for (const Element* current = element; current;
       current = current->FlatTreeParentElement()) {
    if (IsExcludedSubtreeRoot(current)) {
      return current;
    }
    // Up to the nearest group's owner.
    if (IsActualFocusgroup(current->GetFocusgroupData())) {
      return nullptr;
    }
  }
  return nullptr;
}

void UpdateLastFocused(Element& focused_element) {
  Element* const owner = GetFocusgroupOwnerOfItem(&focused_element);
  if (owner &&
      !(owner->GetFocusgroupData().flags & FocusgroupFlags::kNoMemory)) {
    owner->SetFocusgroupLastFocused(focused_element);
  }
}

namespace {

// Which way an arrow key moves, in the writing mode of the element that has the
// focus.
struct FocusgroupDirection {
  bool is_inline;
  bool is_forward;
};

// FocusgroupControllerUtils::FocusgroupDirectionForEvent(): none for another
// key.
std::optional<FocusgroupDirection> FocusgroupDirectionForKey(
    std::u16string_view key,
    const Element& focused_element) {
  // This means arrow keys follow the element's local writing direction (e.g.,
  // an RTL item inside an LTR focusgroup uses RTL key mappings).
  const ComputedStyle* const style = focused_element.GetComputedStyle();
  if (!style) {
    return std::nullopt;
  }
  const WritingDirectionMode writing_direction = style->GetWritingDirection();
  LogicalDirection logical_direction;
  if (key == u"ArrowDown") {
    logical_direction = writing_direction.Bottom();
  } else if (key == u"ArrowRight") {
    logical_direction = writing_direction.Right();
  } else if (key == u"ArrowUp") {
    logical_direction = writing_direction.Top();
  } else if (key == u"ArrowLeft") {
    logical_direction = writing_direction.Left();
  } else {
    return std::nullopt;
  }

  switch (logical_direction) {
    case LogicalDirection::kInlineStart:
      return FocusgroupDirection{.is_inline = true, .is_forward = false};
    case LogicalDirection::kInlineEnd:
      return FocusgroupDirection{.is_inline = true, .is_forward = true};
    case LogicalDirection::kBlockStart:
      return FocusgroupDirection{.is_inline = false, .is_forward = false};
    case LogicalDirection::kBlockEnd:
      return FocusgroupDirection{.is_inline = false, .is_forward = true};
  }
}

// The next item of `owner`'s group after `current_item`, or before it. Nested
// focusgroup subtrees are skipped entirely.
Element* NextFocusgroupItemInDirection(const Element& owner,
                                       const Element& current_item,
                                       bool forward) {
  FocusgroupVisualOrderTraversalContext traversal_context;
  Element* next_element = traversal_context.NextInDirection(
      current_item, forward, /*skip_subtree=*/false);
  while (next_element && IsFlatTreeDescendantOf(*next_element, owner)) {
    // Handle opted-out subtrees and top-layer elements: skip entirely.
    // Top-layer elements are excluded from ancestor focusgroups regardless of
    // whether they define their own focusgroup; they are never entry elements
    // for the ancestor.
    if (HasExplicitOptOut(next_element) ||
        pseudo_class_state::IsInTopLayer(*next_element)) {
      next_element = traversal_context.NextInDirection(*next_element, forward,
                                                       /*skip_subtree=*/true);
      continue;
    }

    // Handle nested focusgroups: they can participate as items in the parent
    // focusgroup if they are keyboard focusable. After checking, we always
    // skip their subtree since their contents belong to the nested focusgroup.
    const bool is_nested =
        IsActualFocusgroup(next_element->GetFocusgroupData());
    if ((is_nested || GetFocusgroupOwnerOfItem(next_element) == &owner) &&
        next_element->IsKeyboardFocusable()) {
      return next_element;
    }
    next_element = traversal_context.NextInDirection(
        *next_element, forward, /*skip_subtree=*/is_nested);
  }
  return nullptr;
}

// Finds the first or last focusgroup item within `owner`'s scope.
Element* FocusgroupItemWithin(const Element& owner, ItemPosition position) {
  FocusgroupVisualOrderTraversalContext traversal_context;
  Element* result = nullptr;
  Element* element = traversal_context.NextInDirection(owner, /*forward=*/true,
                                                       /*skip_subtree=*/false);
  while (element && IsFlatTreeDescendantOf(*element, owner)) {
    // Skip opted-out subtree entirely.
    bool skip_subtree = HasExplicitOptOut(element) ||
                        pseudo_class_state::IsInTopLayer(*element);
    if (!skip_subtree) {
      // Nested focusgroup: check if the owner itself is a focusgroup item, but
      // skip its subtree as its contents belong to the nested focusgroup.
      skip_subtree = IsActualFocusgroup(element->GetFocusgroupData());
      if ((skip_subtree || GetFocusgroupOwnerOfItem(element) == &owner) &&
          element->IsKeyboardFocusable()) {
        if (position == ItemPosition::kFirst) {
          return element;
        }
        result = element;
      }
    }
    element = traversal_context.NextInDirection(*element, /*forward=*/true,
                                                skip_subtree);
  }
  return result;
}

void FocusItem(Element& element, bool forward) {
  element.Focus(
      FocusParams(SelectionBehaviorOnFocus::kReset,
                  forward ? FocusType::kForward : FocusType::kBackward));
}

// FocusgroupController::HandleArrowKeyboardEvent().
bool HandleArrowKey(std::u16string_view key, Element& focused) {
  const std::optional<FocusgroupDirection> direction =
      FocusgroupDirectionForKey(key, focused);
  if (!direction) {
    return false;
  }

  // Only allow linear focusgroup navigation when the focus is on a focusgroup
  // item.
  Element* const owner = GetFocusgroupOwnerOfItem(&focused);
  if (!owner) {
    return false;
  }
  const FocusgroupFlags flags = owner->GetFocusgroupData().flags;
  const FocusgroupFlags axis =
      direction->is_inline ? FocusgroupFlags::kInline : FocusgroupFlags::kBlock;
  if (!(flags & axis)) {
    // Axis not supported; no navigation allowed.
    return false;
  }

  // If the currently focused element is (or is within) an arrow key handler
  // for its focusgroup owner on the navigation axis, do not run focusgroup
  // arrow navigation. The interactive control's native arrow-key behavior
  // should take precedence. Note: Unlike some controls (e.g., text inputs),
  // scroll containers don't consume arrow key events; they scroll but allow
  // the event to propagate. This check is necessary to prevent focusgroup
  // navigation from interfering with native scrolling.
  if (FindDirectionalKeyHandlerRootForAxes(&focused, owner, axis)) {
    return false;
  }

  // Attempt to find next candidate in chosen direction.
  Element* candidate =
      NextFocusgroupItemInDirection(*owner, focused, direction->is_forward);
  if (!candidate) {
    // No candidate found - wrap if allowed for the given direction.
    if (!(flags & (direction->is_inline ? FocusgroupFlags::kWrapInline
                                        : FocusgroupFlags::kWrapBlock))) {
      return false;
    }
    candidate = FocusgroupItemWithin(*owner, direction->is_forward
                                                 ? ItemPosition::kFirst
                                                 : ItemPosition::kLast);
    if (!candidate || candidate == &focused) {
      return false;
    }
  }
  FocusItem(*candidate, direction->is_forward);
  return true;
}

// FocusgroupController::HandleHomeEndKeyboardEvent().
bool HandleHomeOrEndKey(bool is_home, Element& focused) {
  Element* const owner = GetFocusgroupOwnerOfItem(&focused);
  // Do not intercept Home/End for editable elements or controls with native
  // directional-key behavior.
  if (!owner || IsEditable(focused) ||
      FindDirectionalKeyHandlerRootForAxes(
          &focused, owner,
          FocusgroupFlags::kInline | FocusgroupFlags::kBlock)) {
    return false;
  }

  Element* const target = FocusgroupItemWithin(
      *owner, is_home ? ItemPosition::kFirst : ItemPosition::kLast);
  if (!target || target == &focused) {
    return false;
  }
  FocusItem(*target, /*forward=*/!is_home);
  return true;
}

}  // namespace

bool HandleKeyboardEvent(const KeyboardEvent& event, Document& document) {
  const std::u16string key = event.Key();
  const bool is_home_or_end = key == u"Home" || key == u"End";
  if (!is_home_or_end && !key.starts_with(u"Arrow")) {
    return false;
  }
  // Home/End with modifier keys should not trigger focusgroup navigation
  // (e.g., Ctrl+Home scrolls to the document start).
  if (!event.IsTrusted() || event.CtrlKey() || event.MetaKey() ||
      event.ShiftKey() || event.AltKey()) {
    return false;
  }
  Element* const focused = document.FocusedElement();
  if (!focused || focused != event.Target()) {
    // The FocusgroupController shouldn't handle this arrow key event when the
    // focus already moved to a different element than where it came from. The
    // webpage likely had a key-handler that moved the focus.
    return false;
  }
  if (!FindFocusgroupOwner(focused)) {
    return false;
  }
  // A keydown listener can change editable style before default handling.
  document.UpdateStyleAndLayoutTree();
  return is_home_or_end ? HandleHomeOrEndKey(key == u"Home", *focused)
                        : HandleArrowKey(key, *focused);
}

}  // namespace mitto::focusgroup
