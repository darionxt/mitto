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

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_scheduling.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/window.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/origin.h"

namespace mitto {
namespace {

// Whether `a` and `b` are of one site, as net::SchemefulSite compares them.
bool IsSameSite(const url::Origin& a, const url::Origin& b) {
  return a.IsSameOriginWith(b) ||
         (!a.opaque() && !b.opaque() && a.scheme() == b.scheme() &&
          net::registry_controlled_domains::SameDomainOrHost(
              a, b,
              net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES));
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
  // LocalFrame::CanAccessEvent() for a key, whose attribution is the focused
  // frame. None of the events that a Page has yet is a continuous one, which
  // `options` would ask for.
  if (!frame || frame->GetFocusController().FocusedFrame() != frame) {
    return false;
  }
  if (PendingUserInput::HasPending(frame->SessionStorageNamespace())) {
    return true;
  }
  // Blink counts the events of its whole process, so also those that wait for
  // the other windows there: the ones of this frame's browsing context group
  // whose frame that has the focus is of its site.
  const url::Origin origin = window_->GetSecurityOrigin();
  return std::ranges::any_of(frame->RelatedPages(), [&origin](Frame* top) {
    if (!PendingUserInput::HasPending(top->SessionStorageNamespace())) {
      return false;
    }
    const Window* const focused =
        top->GetFocusController().FocusedOrMainFrame().DomWindow();
    return focused && IsSameSite(focused->GetSecurityOrigin(), origin);
  });
}

}  // namespace mitto
