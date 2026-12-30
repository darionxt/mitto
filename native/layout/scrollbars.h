// Copyright 2015 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2003, 2009, 2012 Apple Inc. All rights reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// Copyright (c) 2008, 2009, Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT{
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,{
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2008, 2009 Apple Inc. All Rights Reserved.
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The scrollbars of a scroll container, as far as they take room.
//
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/core/layout/custom_scrollbar.cc
// Upstream: third_party/blink/renderer/core/layout/layout_custom_scrollbar_part.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollbar_theme_aura.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollbar_theme_fluent.cc
// Upstream: ui/native_theme/native_theme_fluent.h

#ifndef MITTO_LAYOUT_SCROLLBARS_H_
#define MITTO_LAYOUT_SCROLLBARS_H_

#include <memory>
#include <optional>

#include "base/memory/stack_allocated.h"
#include "mitto/geometry/physical_size.h"

namespace mitto {

class LayoutBox;
class LayoutObject;

// When a box has a scrollbar along an axis.
enum class ScrollbarMode { kAuto, kAlwaysOff, kAlwaysOn };

struct ScrollbarModes {
  ScrollbarMode horizontal = ScrollbarMode::kAuto;
  ScrollbarMode vertical = ScrollbarMode::kAuto;
};

// Which scrollbars a scroll container has. One that `overflow` asks for is
// there from the start, and an automatic one once a layout has found that the
// content goes beyond the box, which then is laid out again with less room.
//
// They are those of Chrome on Windows, which lie beside the content, not over
// it, or those that ::-webkit-scrollbar gives the box, which are as thick as
// its style says.
class Scrollbars {
 public:
  Scrollbars();
  Scrollbars(const Scrollbars&) = delete;
  Scrollbars& operator=(const Scrollbars&) = delete;
  ~Scrollbars();

  // Keeps the scrollbars that a relayout started with, as two layouts could
  // else take turns in adding and removing one: in `scrollbars` those along the
  // axes it says, and in the boxes inside all of them. It does nothing inside
  // of another one, or without an axis.
  class FreezeScope {
    STACK_ALLOCATED();

   public:
    FreezeScope(Scrollbars* scrollbars, bool horizontal, bool vertical);
    FreezeScope(const FreezeScope&) = delete;
    FreezeScope& operator=(const FreezeScope&) = delete;
    ~FreezeScope();

   private:
    Scrollbars* scrollbars_ = nullptr;
  };

  // How thick the theme makes one in a box of the style of `box`, in layout's
  // pixels.
  static int Thickness(const LayoutBox& box);

  bool HasHorizontal() const { return !!horizontal_; }
  bool HasVertical() const { return !!vertical_; }
  // Whether ::-webkit-scrollbar gave the box one of those that are there.
  bool HasCustom() const;
  // The room that each takes, 0 for one that is not there.
  int HorizontalHeight(const LayoutBox& box) const;
  int VerticalWidth(const LayoutBox& box) const;

  // How thick the one along the block axis is that the box keeps room for,
  // whether it is there or not. Between layouts it is what the last one found.
  int GutterThickness(const LayoutBox& box) const;

  // Adds and removes those that the style alone decides. Has the box laid out
  // if one that is there takes another room from now on.
  void UpdateAfterStyleChange(LayoutBox& box);
  // Adds a vertical one to the viewport, `box`, if it is one that comes and
  // goes with the content. The first layout with a body starts with it, so a
  // page that fits without one is laid out twice, and a page that fits only
  // without one keeps it.
  void ForceVerticalForFirstLayout(const LayoutBox& box);
  // Adds and removes them by what the last layout of the box came to. Returns
  // whether one came or went that takes room in the box's inline direction.
  bool UpdateAfterLayout(const LayoutBox& box);

  // Whether there is something to scroll to, for the user or for scripts alone.
  bool HasOverflow(const LayoutBox& box) const {
    return HasHorizontalOverflow(box) || HasVerticalOverflow(box);
  }

 private:
  struct Bar;

  // How thick `bar` is, which may be null.
  static int ThicknessOf(const Bar* bar, const LayoutBox& box);

  // Whether both are there, or one and what resizes the box, and what is
  // between them has a size.
  bool IsCornerVisible(const LayoutBox& box) const;
  // How thick the ::-webkit-scrollbar of `source` makes one now.
  int CustomThickness(const LayoutObject& source,
                      bool is_horizontal,
                      bool is_enabled,
                      const LayoutBox& box) const;
  // Asks the style again how thick those are that it gave the box. Returns
  // whether that changed.
  bool UpdateThickness(const LayoutBox& box);
  bool UpdateThickness(bool is_horizontal, const LayoutBox& box);
  // Whether there is something to scroll to along them, which the style of
  // those that it gave the box can go by.
  void UpdateEnabled(const LayoutBox& box);
  int ComputeGutterThickness(const LayoutBox& box) const;

  // The size of what can be scrolled to, which is at least that of the box's
  // inside.
  PhysicalSize ContentsSize(const LayoutBox& box) const;

  bool HasHorizontalOverflow(const LayoutBox& box) const;
  bool HasVerticalOverflow(const LayoutBox& box) const;

  // Whether the content would fit if neither were there, where both are there
  // because of each other.
  bool CanRemoveBothAutomatic(const LayoutBox& box,
                              const ScrollbarModes& modes) const;

  // Removes those of another kind or another thickness than the style now asks
  // for, or of the style of another box. UpdateAfterLayout() adds them again.
  bool RemoveOutdated(const LayoutBox& box);

  // Returns whether one that is there takes another room from now on.
  bool Set(bool has_horizontal, bool has_vertical, const LayoutBox& box);
  bool SetOne(bool is_horizontal, bool is_there, const LayoutBox& box);

  bool IsHorizontalFrozen() const;
  bool IsVerticalFrozen() const;

  // Null for one that is not there.
  std::unique_ptr<Bar> horizontal_;
  std::unique_ptr<Bar> vertical_;
  // What GutterThickness() was as the last layout ended.
  std::optional<int> gutter_thickness_;

  // Whether a FreezeScope is for this box, and which axes it froze.
  bool is_freeze_root_ = false;
  bool is_horizontal_frozen_ = false;
  bool is_vertical_frozen_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLLBARS_H_
