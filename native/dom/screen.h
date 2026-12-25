// Copyright (C) 2007 Apple Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSOM View's Screen, a window's `screen`: the Machine's primary display, its
// work area and its orientation, in device-independent pixels. Its event
// handler attribute is a Known Gap, and the display never changes, so no
// change event comes. The screen of a window that has lost its frame has no
// size and no orientation.
//
// Upstream: third_party/blink/renderer/core/frame/screen.cc
// Upstream: ui/display/display_util.cc

#ifndef MITTO_DOM_SCREEN_H_
#define MITTO_DOM_SCREEN_H_

#include <stdint.h>

#include "mitto/dom/event_target.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ScreenOrientation;
class Window;

class Screen final : public EventTarget {
 public:
  static Screen* Create(const PageStart& start, Window& window);

  Screen(const PageStart& start, Window& window);
  ~Screen() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  int32_t AvailWidth() const;
  int32_t AvailHeight() const;
  int32_t Width() const;
  int32_t Height() const;
  uint32_t ColorDepth() const;
  uint32_t PixelDepth() const;
  int32_t AvailLeft() const;
  int32_t AvailTop() const;
  bool IsExtended() const;
  ScreenOrientation* Orientation();

 private:
  // Whether the window has the frame that shows it on the display, as Blink's
  // DomWindow() is null once it has not.
  bool HasFrame() const;

  const cppgc::Member<Window> window_;
  const int width_;
  const int height_;
  const int avail_left_;
  const int avail_top_;
  const int avail_width_;
  const int avail_height_;
  cppgc::Member<ScreenOrientation> orientation_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCREEN_H_
