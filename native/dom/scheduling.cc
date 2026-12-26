// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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

#include "mitto/dom/scheduling.h"

#include <algorithm>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_scheduling.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {
namespace {

// Whether a key waits for the window of `frame`.
bool HasKey(const Frame& frame) {
  return std::ranges::contains(
      PendingUserInput::Pending(frame.SessionStorageNamespace()),
      PendingUserInput::Attribution::kFocusedFrame,
      &PendingUserInput::Event::attribution);
}

// LocalFrame::CanAccessEvent() for the keys that wait, whose attribution is the
// focused frame.
bool HasPendingKey(Frame& frame, const Window& window) {
  if (frame.GetFocusController().FocusedFrame() != &frame) {
    return false;
  }
  if (HasKey(frame)) {
    return true;
  }
  // Blink counts the events of its whole process, so also those that wait for
  // the other windows of this frame's browsing context group, where the frame
  // that has the focus is in this one's process.
  const RendererProcess process = window.Process();
  return std::ranges::any_of(frame.RelatedPages(), [&process](Frame* top) {
    if (!HasKey(*top)) {
      return false;
    }
    const Window* const focused =
        top->GetFocusController().FocusedOrMainFrame().DomWindow();
    return focused && IsInSameProcess(focused->Process(), process);
  });
}

// The same for the events of the mouse, whose attribution is the frame that
// they are for: any document of its process whose origin has access to its own
// knows of them. The moves count, also those that wait for a frame, only if
// `include_continuous`.
bool HasPendingMouseEvent(Frame& frame,
                          const Window& window,
                          bool include_continuous) {
  const auto is_pending_in = [&window, include_continuous](Frame* page) {
    const FrameWidget& widget = page->GetFrameWidget();
    std::vector<gfx::PointF> positions;
    if (include_continuous) {
      for (const WebMouseEvent& move : widget.queued_moves()) {
        positions.push_back(move.position_in_widget);
      }
    }
    for (const PendingUserInput::Event& event :
         PendingUserInput::Pending(page->SessionStorageNamespace())) {
      if (event.attribution == PendingUserInput::Attribution::kTargetedFrame &&
          (include_continuous || !event.is_continuous)) {
        positions.push_back(event.position);
      }
    }
    return std::ranges::any_of(positions, [&](const gfx::PointF& position) {
      const Window* const target = widget.FrameAt(position).DomWindow();
      return target && IsInSameProcess(target->Process(), window.Process()) &&
             Window::CanAccess(window, *target);
    });
  };
  return is_pending_in(&frame) ||
         std::ranges::any_of(frame.RelatedPages(), is_pending_in);
}

}  // namespace

Scheduling::Scheduling(Window* window) : window_(window) {}

Scheduling::~Scheduling() = default;

const bindings::WrapperTypeInfo* Scheduling::GetWrapperTypeInfo() const {
  return &bindings::V8Scheduling::kWrapperTypeInfo;
}

void Scheduling::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
}

bool Scheduling::IsInputPending(
    const bindings::IsInputPendingOptions& options) const {
  Frame* const frame = window_ ? window_->GetFrame() : nullptr;
  return frame &&
         (HasPendingKey(*frame, *window_) ||
          HasPendingMouseEvent(*frame, *window_, options.include_continuous));
}

}  // namespace mitto
