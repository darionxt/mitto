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

#include "mitto/layout/scrollbars.h"

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// The thickness of a scrollbar of the Fluent theme, which Windows 11 has, in
// device-independent pixels, and the share of it that a thin one has.
constexpr float kThickness = 15;
constexpr float kThinProportion = 2.f / 3.f;

// How many FreezeScopes are in force: one, or none.
int g_freeze_scopes = 0;

ScrollbarMode ModeFor(EOverflow overflow) {
  switch (overflow) {
    case EOverflow::kScroll:
      return ScrollbarMode::kAlwaysOn;
    case EOverflow::kHidden:
    case EOverflow::kClip:
    case EOverflow::kVisible:
      return ScrollbarMode::kAlwaysOff;
    case EOverflow::kAuto:
    case EOverflow::kOverlay:
      return ScrollbarMode::kAuto;
  }
}

ScrollbarModes ModesFor(const LayoutBox& box) {
  if (box.Style().ScrollbarWidth() == EScrollbarWidth::kNone) {
    return {.horizontal = ScrollbarMode::kAlwaysOff,
            .vertical = ScrollbarMode::kAlwaysOff};
  }
  return {.horizontal = ModeFor(box.Style().OverflowX()),
          .vertical = ModeFor(box.Style().OverflowY())};
}

// ScrollbarStyleSource(): what is around an anonymous box, as a fieldset's
// content has none of its style's `scrollbar-width`.
const ComputedStyle& StyleOfScrollbars(const LayoutBox& box) {
  return box.GetNode() || !box.Parent() ? box.Style() : box.Parent()->Style();
}

// The size inside the borders, with the room of the scrollbars or without it.
PhysicalSize InnerSize(const LayoutBox& box, bool with_scrollbars) {
  PhysicalBoxStrut insets = box.BorderOutsets();
  if (!with_scrollbars) {
    insets += box.ComputeScrollbars();
  }
  const PhysicalSize border_box = box.StitchedSize();
  PhysicalSize size(border_box.width - insets.HorizontalSum(),
                    border_box.height - insets.VerticalSum());
  size.ClampNegativeToZero();
  return size;
}

}  // namespace

Scrollbars::FreezeScope::FreezeScope(Scrollbars* scrollbars,
                                     bool horizontal,
                                     bool vertical) {
  if (!scrollbars || g_freeze_scopes || (!horizontal && !vertical)) {
    return;
  }
  scrollbars_ = scrollbars;
  scrollbars_->is_freeze_root_ = true;
  scrollbars_->is_horizontal_frozen_ = horizontal;
  scrollbars_->is_vertical_frozen_ = vertical;
  ++g_freeze_scopes;
}

Scrollbars::FreezeScope::~FreezeScope() {
  if (!scrollbars_) {
    return;
  }
  --g_freeze_scopes;
  scrollbars_->is_freeze_root_ = false;
  scrollbars_->is_horizontal_frozen_ = false;
  scrollbars_->is_vertical_frozen_ = false;
}

// static
int Scrollbars::Thickness(const LayoutBox& box) {
  const EScrollbarWidth width = StyleOfScrollbars(box).ScrollbarWidth();
  if (width == EScrollbarWidth::kNone) {
    return 0;
  }
  // ScrollableArea::ScaleFromDIP(): the display's scale alone. The zoom of a
  // frame's element makes no scrollbar in the frame wider.
  const Window* const window = box.GetDocument().DefaultView();
  const float scale = window ? static_cast<float>(window->Start().scale) : 1;
  return base::ClampRound(
      kThickness * (width == EScrollbarWidth::kThin ? kThinProportion : 1) *
      scale);
}

int Scrollbars::HorizontalHeight(const LayoutBox& box) const {
  return has_horizontal_ ? Thickness(box) : 0;
}

int Scrollbars::VerticalWidth(const LayoutBox& box) const {
  return has_vertical_ ? Thickness(box) : 0;
}

void Scrollbars::UpdateAfterStyleChange(const LayoutBox& box) {
  if (RemoveOutdated(box)) {
    return;
  }
  // An automatic one stays as it is until the next layout.
  const ScrollbarModes modes = ModesFor(box);
  Set(modes.horizontal == ScrollbarMode::kAuto
          ? has_horizontal_
          : modes.horizontal == ScrollbarMode::kAlwaysOn,
      modes.vertical == ScrollbarMode::kAuto
          ? has_vertical_
          : modes.vertical == ScrollbarMode::kAlwaysOn,
      box);
}

void Scrollbars::ForceVerticalForFirstLayout(const LayoutBox& box) {
  if (ModesFor(box).vertical == ScrollbarMode::kAuto) {
    Set(has_horizontal_, /*has_vertical=*/true, box);
  }
}

bool Scrollbars::UpdateAfterLayout(const LayoutBox& box) {
  RemoveOutdated(box);

  const ScrollbarModes modes = ModesFor(box);
  bool needs_horizontal = modes.horizontal == ScrollbarMode::kAlwaysOn;
  bool needs_vertical = modes.vertical == ScrollbarMode::kAlwaysOn;
  // No automatic one is added where nothing of the content can be seen.
  const PhysicalSize visible_size = InnerSize(box, /*with_scrollbars=*/true);
  if (modes.horizontal == ScrollbarMode::kAuto) {
    needs_horizontal =
        HasHorizontalOverflow(box) && visible_size.height.Round();
  }
  if (modes.vertical == ScrollbarMode::kAuto) {
    needs_vertical = HasVerticalOverflow(box) && visible_size.width.Round();
  }

  const bool is_horizontal_frozen = IsHorizontalFrozen();
  const bool is_vertical_frozen = IsVerticalFrozen();
  if (!is_horizontal_frozen && !is_vertical_frozen &&
      (needs_horizontal || needs_vertical) &&
      CanRemoveBothAutomatic(box, modes)) {
    needs_horizontal = false;
    needs_vertical = false;
  }

  const bool horizontal_should_change = needs_horizontal != has_horizontal_;
  const bool vertical_should_change = needs_vertical != has_vertical_;
  if ((!horizontal_should_change || is_horizontal_frozen) &&
      (!vertical_should_change || is_vertical_frozen)) {
    return false;
  }
  Set(needs_horizontal, needs_vertical, box);
  return box.IsHorizontalWritingMode() ? vertical_should_change
                                       : horizontal_should_change;
}

PhysicalSize Scrollbars::ContentsSize(const LayoutBox& box) const {
  PhysicalRect contents = box.ScrollableOverflowRect();
  contents.Unite(
      PhysicalRect(contents.offset, InnerSize(box, /*with_scrollbars=*/false)));
  return contents.size;
}

bool Scrollbars::HasHorizontalOverflow(const LayoutBox& box) const {
  const LayoutUnit client_width =
      InnerSize(box, /*with_scrollbars=*/true).width - VerticalWidth(box);
  return ContentsSize(box).width.Round() > client_width.Round();
}

bool Scrollbars::HasVerticalOverflow(const LayoutBox& box) const {
  const LayoutUnit client_height =
      InnerSize(box, /*with_scrollbars=*/true).height - HorizontalHeight(box);
  return ContentsSize(box).height.Round() > client_height.Round();
}

bool Scrollbars::CanRemoveBothAutomatic(const LayoutBox& box,
                                        const ScrollbarModes& modes) const {
  if (modes.horizontal != ScrollbarMode::kAuto ||
      modes.vertical != ScrollbarMode::kAuto) {
    return false;
  }
  const PhysicalSize contents_size = ContentsSize(box);
  const PhysicalSize size = InnerSize(box, /*with_scrollbars=*/true);
  return contents_size.width <= size.width &&
         contents_size.height <= size.height;
}

bool Scrollbars::RemoveOutdated(const LayoutBox& box) {
  if ((!has_horizontal_ && !has_vertical_) ||
      width_ == StyleOfScrollbars(box).ScrollbarWidth()) {
    return false;
  }
  // Frozen or not.
  has_horizontal_ = false;
  has_vertical_ = false;
  return true;
}

void Scrollbars::Set(bool has_horizontal,
                     bool has_vertical,
                     const LayoutBox& box) {
  if (!IsHorizontalFrozen()) {
    has_horizontal_ = has_horizontal;
  }
  if (!IsVerticalFrozen()) {
    has_vertical_ = has_vertical;
  }
  width_ = StyleOfScrollbars(box).ScrollbarWidth();
}

bool Scrollbars::IsHorizontalFrozen() const {
  return is_freeze_root_ ? is_horizontal_frozen_ : g_freeze_scopes > 0;
}

bool Scrollbars::IsVerticalFrozen() const {
  return is_freeze_root_ ? is_vertical_frozen_ : g_freeze_scopes > 0;
}

}  // namespace mitto
