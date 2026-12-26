// Copyright 2022 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Focusgroup, as Chrome 157 has it on: the focusgroup attribute, which makes
// its element the owner of a group whose items sequential navigation visits
// as one stop per segment, at the segment's entry, and among which the arrow
// keys, Home and End move the focus. FocusgroupV2's grid and feed behaviours
// and their modifiers are off in Chrome 157, as here.
//
// Upstream: third_party/blink/renderer/core/dom/focusgroup_flags.h
// Upstream: third_party/blink/renderer/core/dom/focusgroup_flags.cc
// Upstream: third_party/blink/renderer/core/page/focusgroup_controller.h
// Upstream: third_party/blink/renderer/core/page/focusgroup_controller_utils.h
// Upstream: third_party/blink/renderer/core/page/focusgroup_controller_utils.cc
// Upstream: third_party/blink/renderer/core/dom/focusgroup_dom_token_list.cc

#ifndef MITTO_DOM_FOCUSGROUP_H_
#define MITTO_DOM_FOCUSGROUP_H_

#include <stdint.h>

#include <string_view>
#include <utility>

namespace mitto {

class Document;
class Element;
class KeyboardEvent;

namespace focusgroup {

enum class FocusgroupBehavior : uint8_t {
  kNoBehavior,
  kToolbar,
  kTablist,
  kRadiogroup,
  kListbox,
  kMenu,
  kMenubar,
  // FocusgroupV2's, which Chrome 157 has off.
  kFeed,
  kGrid,
  // focusgroup="none", which takes its subtree out of the group around it.
  kOptOut,
};

enum FocusgroupFlags : uint16_t {
  kNone = 0,
  // The axes that the arrow keys move along.
  kInline = 1 << 0,
  kBlock = 1 << 1,
  // Whether a move past an edge goes on from the other.
  kWrapInline = 1 << 2,
  kWrapBlock = 1 << 3,
  // A grid's, of FocusgroupV2.
  kRowFlow = 1 << 4,
  kColFlow = 1 << 5,
  // The group does not keep the item that last had the focus.
  kNoMemory = 1 << 6,
  // FocusgroupV2's.
  kItemControls = 1 << 7,
  kManual = 1 << 8,
};

inline constexpr FocusgroupFlags operator&(FocusgroupFlags a,
                                           FocusgroupFlags b) {
  return static_cast<FocusgroupFlags>(std::to_underlying(a) &
                                      std::to_underlying(b));
}
inline constexpr FocusgroupFlags operator|(FocusgroupFlags a,
                                           FocusgroupFlags b) {
  return static_cast<FocusgroupFlags>(std::to_underlying(a) |
                                      std::to_underlying(b));
}
inline FocusgroupFlags& operator|=(FocusgroupFlags& a, FocusgroupFlags b) {
  return a = a | b;
}

// What an element's focusgroup attribute says, as ParseFocusgroup() gives it.
struct FocusgroupData {
  FocusgroupBehavior behavior = FocusgroupBehavior::kNoBehavior;
  FocusgroupFlags flags = FocusgroupFlags::kNone;

  bool operator==(const FocusgroupData& other) const = default;
};

// The value of the attribute `input` of `element`, with Chrome's console
// warnings and errors to the element's window for what it does not take,
// including an error for no value, as for an attribute that a page removed.
FocusgroupData ParseFocusgroup(const Element& element,
                               std::u16string_view input);
// Whether the data makes its element the owner of a focusgroup: a behaviour
// but focusgroup="none".
bool IsActualFocusgroup(const FocusgroupData& data);
// What focusGroup.supports() takes, lowercased.
bool IsValidFocusgroupToken(std::u16string_view token);

// The owner of the focusgroup that the element is in, the nearest in the flat
// tree, or null if there is none or focusgroup="none" comes first.
Element* FindFocusgroupOwner(const Element* element);

// The rest are FocusgroupControllerUtils'.

enum class ItemPosition { kFirst, kLast };

// The owner of the group that a focusable element is an item of, or null for
// one that can't have the focus or that the top layer or focusgroup="none"
// takes out.
Element* GetFocusgroupOwnerOfItem(const Element* element);
// Element::NativeArrowKeyAxes() and its overrides: the axes along which the
// element uses the arrow keys itself, such as a text field, a select, a frame,
// an editing host or a focusable scroller, which Tab can still leave a group
// from.
FocusgroupFlags NativeArrowKeyAxes(const Element& element);
// The element, or its ancestor up to its group's owner, that uses the arrow
// keys along an axis of the group, for the element that has the focus.
const Element* GetDirectionalKeyHandlerRootForFocusedElement(
    const Document& document);
// The first or last item of the segment that `item` is in: the items of its
// group that no nested group or excluded subtree with something focusable
// cuts off from it. Null for an element that the keyboard can't focus or that
// is in no group.
const Element* FocusgroupItemInSegment(const Element& item,
                                       ItemPosition position);
// The item of a segment that sequential navigation stops at: the one that has
// the focus, else the one its group remembers, else the first with
// focusgroupstart, else the first.
const Element* GetEntryElementForFocusgroupSegmentFromFirst(
    const Element& first_item_in_segment,
    const Element& owner);
bool IsEntryElementForFocusgroupSegment(const Element& item,
                                        const Element& owner);
// Whether the element is an item of a group but not its segment's entry.
bool IsNonEntryFocusgroupScopeOwner(const Element& element);
// The element or its ancestor below the nearest group's owner that
// focusgroup="none" or the top layer takes out of the group, or null.
const Element* FindExcludedSubtreeRoot(const Element* element);
// Document::UpdateFocusgroupLastFocused(): the group of the element that got
// the focus remembers it, unless it says nomemory.
void UpdateLastFocused(Element& focused_element);

// FocusgroupController::HandleKeyboardEvent(): moves the focus within the group
// of the focused element that `event`, the keydown of an arrow key, Home or End
// without a modifier, came from. Whether it moved.
bool HandleKeyboardEvent(const KeyboardEvent& event, Document& document);

}  // namespace focusgroup

using FocusgroupFlags = focusgroup::FocusgroupFlags;
using FocusgroupData = focusgroup::FocusgroupData;

}  // namespace mitto

#endif  // MITTO_DOM_FOCUSGROUP_H_
