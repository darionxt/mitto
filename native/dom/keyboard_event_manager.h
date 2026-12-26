// Copyright 2016 The Chromium Authors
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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// What a frame does with a key that comes to it: the keydown, keypress or keyup
// at the element with the focus, and the user activation that a key gives.
//
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.h
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.cc
// Upstream: third_party/blink/renderer/core/input/event_handling_util.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc

#ifndef MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_
#define MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_

#include "mitto/dom/web_input_event.h"

namespace mitto {

class Frame;
struct WebKeyboardEvent;

class KeyboardEventManager {
 public:
  // `frame`'s document gets `key`. A listener may take the frame away, which
  // lives until the task ends.
  static WebInputEventResult KeyEvent(Frame& frame,
                                      const WebKeyboardEvent& key);
};

}  // namespace mitto

#endif  // MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_
