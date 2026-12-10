/*
 * Copyright (C) 2009 Google Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *     * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following disclaimer
 * in the documentation and/or other materials provided with the
 * distribution.
 *     * Neither the name of Google Inc. nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "mitto/dom/navigation_policy.h"

#include "mitto/bindings/interfaces_without_class.h"
#include "mitto/bindings/known_gap.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// Whether `event` is of the interface `info` or one that inherits from it.
bool IsEventOf(const Event& event, const bindings::WrapperTypeInfo& info) {
  for (const bindings::WrapperTypeInfo* type = event.GetWrapperTypeInfo(); type;
       type = type->parent) {
    if (type == &info) {
      return true;
    }
  }
  return false;
}

// NavigationPolicyFromEventInternal(): a MouseEvent's button and keys, or a
// KeyboardEvent's keys, which simulate a click of the first button.
NavigationPolicy NavigationPolicyFromEventInternal(const Event* event,
                                                   bool mac) {
  if (!event) {
    return NavigationPolicy::kCurrentTab;
  }
  const bool mouse =
      IsEventOf(*event, bindings::V8MouseEvent::kWrapperTypeInfo);
  if (!mouse &&
      !IsEventOf(*event, bindings::V8KeyboardEvent::kWrapperTypeInfo)) {
    return NavigationPolicy::kCurrentTab;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  // Reading an attribute may make the event's wrapper, which leaves the event
  // as it was.
  Event& source = const_cast<Event&>(*event);
  const auto flag = [&](const char* name) {
    return bindings::EventOfInterfaceAttribute(isolate, source, name)
        ->BooleanValue(isolate);
  };
  int16_t button = 0;
  if (mouse) {
    button = static_cast<int16_t>(
        bindings::EventOfInterfaceAttribute(isolate, source, "button")
            ->Int32Value(context)
            .FromMaybe(0));
  }
  return NavigationPolicyFromEventModifiers(button, flag("ctrlKey"),
                                            flag("shiftKey"), flag("altKey"),
                                            flag("metaKey"), mac);
}

}  // namespace

NavigationPolicy NavigationPolicyFromEventModifiers(int16_t button,
                                                    bool ctrl,
                                                    bool shift,
                                                    bool alt,
                                                    bool meta,
                                                    bool mac) {
  const bool new_tab_modifier = (button == 1) || (mac ? meta : ctrl);
  if (new_tab_modifier && alt && !shift) {
    return NavigationPolicy::kSplitView;
  }
  if (!new_tab_modifier && !shift && !alt) {
    return NavigationPolicy::kCurrentTab;
  } else if (new_tab_modifier) {
    return shift ? NavigationPolicy::kNewForegroundTab
                 : NavigationPolicy::kNewBackgroundTab;
  }
  return shift ? NavigationPolicy::kNewWindow : NavigationPolicy::kDownload;
}

NavigationPolicy NavigationPolicyFromEvent(const Event* event,
                                           const Window& window) {
  const NavigationPolicy event_policy = NavigationPolicyFromEventInternal(
      event, window.Start().navigator.platform == "MacIntel");
  // NavigationPolicyFromCurrentEvent() is the current tab, as no person's
  // input event is being handled.
  switch (event_policy) {
    // No downloads from synthesized events without user intention.
    case NavigationPolicy::kDownload:
    // No split view from synthesized events without user intention.
    case NavigationPolicy::kSplitView:
      return NavigationPolicy::kCurrentTab;
    // No "tab-unders" from synthesized events without user intention.
    case NavigationPolicy::kNewBackgroundTab:
      return NavigationPolicy::kNewForegroundTab;
    case NavigationPolicy::kCurrentTab:
    case NavigationPolicy::kNewForegroundTab:
    case NavigationPolicy::kNewWindow:
      return event_policy;
  }
}

NavigationPolicy NavigationPolicyForFrame(NavigationPolicy policy,
                                          bool untrusted_event,
                                          const Window& window) {
  // A sandboxed iframe with popup restrictions should not be able to open a
  // new browsing context by emulating a user gesture in JS (e.g. Ctrl+click),
  // as kIgnoreSyntheticClicksForSandboxPropagation, on by default, extends to
  // a sandbox that pop-ups do not escape.
  if (policy != NavigationPolicy::kCurrentTab && untrusted_event &&
      window.HasDocument() &&
      (window.GetDocument().IsSandboxed(SandboxFlags::kPopups) ||
       window.GetDocument().IsSandboxed(
           SandboxFlags::kPropagatesToAuxiliaryBrowsingContexts))) {
    return NavigationPolicy::kCurrentTab;
  }
  return policy;
}

}  // namespace mitto
