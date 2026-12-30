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
//
// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Apple Computer, Inc.  All rights reserved.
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
// Which box a key scrolls: Blink's ScrollManager without the scrolls of the
// wheel and of touch and the boxes that the mouse resizes, and the frames that
// a scroll goes on to, which its LocalFrame finds. A key does not go to the
// snap positions of a box here.
//
// Upstream: third_party/blink/public/mojom/input/scroll_direction.mojom
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/core/input/scroll_manager.cc
// Upstream: third_party/blink/renderer/core/input/scroll_manager.h
// Upstream: third_party/blink/renderer/core/scroll/scroll_types.h

#ifndef MITTO_DOM_SCROLL_MANAGER_H_
#define MITTO_DOM_SCROLL_MANAGER_H_

#include "mitto/layout/scrollable_area.h"

namespace mitto {

class Frame;
class Node;

// mojom::blink::ScrollDirection, of which a key's scrolls have these.
enum class ScrollDirection {
  kScrollUpIgnoringWritingMode,
  kScrollDownIgnoringWritingMode,
  kScrollLeftIgnoringWritingMode,
  kScrollRightIgnoringWritingMode,
  kScrollBlockDirectionBackward,
  kScrollBlockDirectionForward,
};

class ScrollManager {
 public:
  enum class LogicalScrollResult {
    // Nothing in the frame scrolls that way, and one around it may.
    kBubbled,
    kScrolled,
    // A box that keeps its scrolls to itself is at its end.
    kContained,
  };

  // Scrolls the innermost box around `start_node` that can go further in
  // `direction`. For null that is the element with the focus, or else what the
  // mouse was last pressed on. The `scrollend` of a scroll `via_key` waits for
  // the key to come up.
  static LogicalScrollResult LogicalScroll(Frame& frame,
                                           ScrollDirection direction,
                                           ScrollGranularity granularity,
                                           Node* start_node,
                                           bool via_key);
  // The same, and if nothing in `frame` scrolls that way, the frames around it.
  // Returns whether something did, or kept the scroll to itself.
  static bool BubblingScroll(Frame& frame,
                             ScrollDirection direction,
                             ScrollGranularity granularity,
                             Node* start_node,
                             bool via_key);
};

}  // namespace mitto

#endif  // MITTO_DOM_SCROLL_MANAGER_H_
