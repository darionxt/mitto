// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a move of the focus to an element says of itself, as Blink's
// FocusParams: why it moves (FocusType), whether a script or the user moved it
// (FocusTrigger), what happens to a text control's selection, whether the
// element that loses the focus hears of it, and the FocusOptions of focus().
//
// Upstream: third_party/blink/renderer/core/dom/focus_params.h
// Upstream: third_party/blink/public/mojom/input/focus_type.mojom

#ifndef MITTO_DOM_FOCUS_PARAMS_H_
#define MITTO_DOM_FOCUS_PARAMS_H_

#include "mitto/bindings/dictionaries.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Frame;
class InputDeviceCapabilities;

// Blink's mojom::blink::FocusType: how the focus came to move. kNone is a
// move that no input made, and kScript one that a script's focus() made.
enum class FocusType {
  kNone,
  // Sequential navigation: Tab, Shift+Tab.
  kForward,
  kBackward,
  kSpatialNavigation,
  kMouse,
  kAccessKey,
  // The page got the focus, or lost it.
  kPage,
  kScript,
};

// What a text control does with its selection when it takes the focus: select
// all of its text, put back the selection it had, or leave it.
enum class SelectionBehaviorOnFocus { kReset, kRestore, kNone };

// Whether the user or a script moved the focus.
enum class FocusTrigger { kUserGesture, kScript };

// Whether the element that loses the focus gets blur, focusout and
// DOMFocusOut. Blink drops them for an element that is removed only with its
// OmitBlurEventOnElementRemoval, which is a test's in Chrome 157, so every
// removal fires them.
enum class BlurEventBehavior { kFire, kDropWhenRemoving };

struct FocusParams {
  STACK_ALLOCATED();

 public:
  FocusParams() = default;
  explicit FocusParams(FocusTrigger focus_trigger)
      : focus_trigger(focus_trigger) {}
  FocusParams(SelectionBehaviorOnFocus selection,
              FocusType focus_type,
              const bindings::FocusOptions& focus_options = {},
              FocusTrigger focus_trigger = FocusTrigger::kScript,
              Frame* initiator_frame = nullptr,
              InputDeviceCapabilities* source_capabilities = nullptr)
      : selection_behavior(selection),
        type(focus_type),
        options(focus_options),
        focus_trigger(focus_trigger),
        initiator_frame(initiator_frame),
        source_capabilities(source_capabilities) {}

  SelectionBehaviorOnFocus selection_behavior =
      SelectionBehaviorOnFocus::kRestore;
  FocusType type = FocusType::kNone;
  bindings::FocusOptions options;
  BlurEventBehavior blur_event_behavior = BlurEventBehavior::kFire;
  FocusTrigger focus_trigger = FocusTrigger::kScript;
  // The frame whose script asked for the move, or null for the element's own,
  // which a permissions policy of BlockingFocusWithoutUserActivation would
  // read: off in Chrome 157.
  Frame* initiator_frame = nullptr;
  // The device whose input moved the focus, which the focus events give as
  // their sourceCapabilities, or null for a script's move.
  InputDeviceCapabilities* source_capabilities = nullptr;
};

}  // namespace mitto

#endif  // MITTO_DOM_FOCUS_PARAMS_H_
