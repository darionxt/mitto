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

// What a click or a key asks of the navigation that it starts, as Blink's
// NavigationPolicy has it: the current tab, unless its modifier keys or its
// button ask for a new tab, a new window or a download. Every event decides it
// as Blink decides it for a synthesized one, a key's too: no download and no
// split view, and a foreground tab for a background one; what a person's own
// event adds comes with the mouse (roadmap, M9). A navigation that asks for
// anything but the current tab asks for a new window, which a Page refuses, as
// Chrome's pop-up blocker does without the user's activation, so nothing
// navigates.
//
// Upstream: third_party/blink/renderer/core/loader/navigation_policy.h
// Upstream: third_party/blink/renderer/core/loader/navigation_policy.cc

#ifndef MITTO_DOM_NAVIGATION_POLICY_H_
#define MITTO_DOM_NAVIGATION_POLICY_H_

#include <stdint.h>

namespace mitto {

class Event;
class Window;

enum class NavigationPolicy {
  kCurrentTab,
  kDownload,
  kNewBackgroundTab,
  kNewForegroundTab,
  kNewWindow,
  kSplitView,
};

// NavigationPolicyFromEventModifiers(): the new tab's modifier is Meta for a
// Persona of macOS, `mac`, and Ctrl for the others, as Chrome's build for
// each has it.
NavigationPolicy NavigationPolicyFromEventModifiers(int16_t button,
                                                    bool ctrl,
                                                    bool shift,
                                                    bool alt,
                                                    bool meta,
                                                    bool mac);

// NavigationPolicyFromEvent(): of `event`, a MouseEvent's button and modifier
// keys or a KeyboardEvent's keys, in `window`, whose Persona's platform says
// which key opens a new tab, as for an event that no person's input made.
NavigationPolicy NavigationPolicyFromEvent(const Event* event,
                                           const Window& window);

// FrameTree::FindOrCreateFrameForNavigation(): the policy of a navigation
// that `window` starts, which takes it as the current tab where the window's
// sandbox withholds pop-ups or does not let them escape it, and the event
// that asks for another came from a script, `untrusted_event`.
NavigationPolicy NavigationPolicyForFrame(NavigationPolicy policy,
                                          bool untrusted_event,
                                          const Window& window);

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATION_POLICY_H_
