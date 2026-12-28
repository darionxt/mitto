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

#include "mitto/layout/scrollbars.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/selector_checker.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "v8/include/cppgc/persistent.h"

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
// content has none of its style's `scrollbar-width`. The viewport has the
// ::-webkit-scrollbar of the body, or else that of the root element, neither of
// which its own style has.
const LayoutObject& StyleSourceOf(const LayoutBox& box) {
  if (!box.IsLayoutView()) {
    const LayoutObject* const parent = box.GetNode() ? nullptr : box.Parent();
    return parent ? *parent : box;
  }
  if (box.Style().UsesStandardScrollbarStyle()) {
    return box;
  }
  const Document& document = box.GetDocument();
  const Element* const body = document.Body();
  const LayoutObject* const body_box = body ? body->GetLayoutObject() : nullptr;
  if (body_box && body_box->IsBox() &&
      body_box->Style().HasCustomScrollbarStyle()) {
    return *body_box;
  }
  const Element* const root = document.DocumentElement();
  const LayoutObject* const root_box = root ? root->GetLayoutObject() : nullptr;
  return root_box && root_box->Style().HasCustomScrollbarStyle() ? *root_box
                                                                 : box;
}

// Whether `source`, what StyleSourceOf() gives, has a ::-webkit-scrollbar for
// the box: PaintLayerScrollableArea::GetElementForScrollStart() knows no
// anonymous box but a fieldset's content.
bool IsCustomBy(const LayoutObject& source) {
  return source.IsBox() && source.GetElement() &&
         source.Style().HasCustomScrollbarStyle();
}

// ScrollbarTheme::ScrollbarThickness() of the Fluent theme.
int ThemeThickness(EScrollbarWidth width, const Document& document) {
  if (width == EScrollbarWidth::kNone) {
    return 0;
  }
  // ScrollableArea::ScaleFromDIP(): the display's scale alone. The zoom of a
  // frame's element makes no scrollbar in the frame wider.
  const Window* const window = document.DefaultView();
  const float scale = window ? static_cast<float>(window->Start().scale) : 1;
  return base::ClampRound(
      kThickness * (width == EScrollbarWidth::kThin ? kThinProportion : 1) *
      scale);
}

// LayoutCustomScrollbarPart::ComputeSize(), where a percentage is of nothing.
int SizeOfPart(const Length& length,
               const ComputedStyle& style,
               const Document& document) {
  if (!length.HasAutoOrContentOrIntrinsic() && !length.HasStretch()) {
    CHECK(length.HasOnlyFixedAndPercent());
    return MinimumValueForLength(length, LayoutUnit()).ToInt();
  }
  return ThemeThickness(style.ScrollbarWidth(), document);
}

// LayoutCustomScrollbarPart::ComputeThickness() for a scrollbar's own style.
int ThicknessOfPart(const ComputedStyle& style,
                    bool is_horizontal,
                    const Document& document) {
  const Length& length = is_horizontal ? style.Height() : style.Width();
  const Length& min = is_horizontal ? style.MinHeight() : style.MinWidth();
  const Length& max = is_horizontal ? style.MaxHeight() : style.MaxWidth();
  const int size = SizeOfPart(length, style, document);
  const int min_size = min.IsAuto() ? 0 : SizeOfPart(min, style, document);
  const int max_size = max.IsNone() ? size : SizeOfPart(max, style, document);
  return std::max(min_size, std::min(max_size, size));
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

// Blink's Scrollbar and CustomScrollbar.
struct Scrollbars::Bar {
  explicit Bar(const LayoutObject& source)
      : is_custom(IsCustomBy(source)),
        width(source.Style().ScrollbarWidth()),
        style_source(&source),
        custom_thickness(ThemeThickness(width, source.GetDocument())) {}

  // Whether ::-webkit-scrollbar gave it to the box.
  const bool is_custom;
  // The `scrollbar-width` that it was made with.
  const EScrollbarWidth width;
  // What StyleSourceOf() was, or null once that is gone.
  const cppgc::WeakPersistent<const LayoutObject> style_source;
  // How thick a custom one is. It is as thick as the theme's until the first
  // UpdateThickness(), by which the other one may tell that there is a corner.
  int custom_thickness;
  // Whether there is something to scroll to along it, for a custom one.
  bool is_enabled = true;
};

Scrollbars::Scrollbars() = default;

Scrollbars::~Scrollbars() = default;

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
  return ThemeThickness(StyleSourceOf(box).Style().ScrollbarWidth(),
                        box.GetDocument());
}

bool Scrollbars::HasCustom() const {
  return (horizontal_ && horizontal_->is_custom) ||
         (vertical_ && vertical_->is_custom);
}

int Scrollbars::HorizontalHeight(const LayoutBox& box) const {
  return ThicknessOf(horizontal_.get(), box);
}

int Scrollbars::VerticalWidth(const LayoutBox& box) const {
  return ThicknessOf(vertical_.get(), box);
}

int Scrollbars::GutterThickness(const LayoutBox& box) const {
  return gutter_thickness_ && !box.NeedsLayout() ? *gutter_thickness_
                                                 : ComputeGutterThickness(box);
}

void Scrollbars::UpdateAfterStyleChange(LayoutBox& box) {
  if (RemoveOutdated(box)) {
    return;
  }
  // An automatic one stays as it is until the next layout.
  const ScrollbarModes modes = ModesFor(box);
  const bool did_set_change =
      Set(modes.horizontal == ScrollbarMode::kAuto
              ? HasHorizontal()
              : modes.horizontal == ScrollbarMode::kAlwaysOn,
          modes.vertical == ScrollbarMode::kAuto
              ? HasVertical()
              : modes.vertical == ScrollbarMode::kAlwaysOn,
          box);
  // Once more, now that each knows of the other.
  const bool did_change = UpdateThickness(box);
  if (did_set_change || did_change) {
    // As with a border of another width, the lines in the box are laid out
    // again too.
    box.SetChildNeedsLayout();
    box.SetNeedsLayout();
  }
}

void Scrollbars::ForceVerticalForFirstLayout(const LayoutBox& box) {
  if (ModesFor(box).vertical == ScrollbarMode::kAuto) {
    Set(HasHorizontal(), /*has_vertical=*/true, box);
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

  const bool horizontal_should_change = needs_horizontal != HasHorizontal();
  const bool vertical_should_change = needs_vertical != HasVertical();
  const bool will_change =
      (horizontal_should_change && !is_horizontal_frozen) ||
      (vertical_should_change && !is_vertical_frozen);
  // BlockNode::Layout() sees by itself that one takes another room.
  if (will_change) {
    Set(needs_horizontal, needs_vertical, box);
  }
  UpdateEnabled(box);
  gutter_thickness_.reset();
  if (box.HasScrollbarGutter()) {
    gutter_thickness_ = ComputeGutterThickness(box);
  }
  return will_change &&
         (box.IsHorizontalWritingMode() ? vertical_should_change
                                        : horizontal_should_change);
}

// static
int Scrollbars::ThicknessOf(const Bar* bar, const LayoutBox& box) {
  if (!bar) {
    return 0;
  }
  return bar->is_custom ? bar->custom_thickness : Thickness(box);
}

bool Scrollbars::IsCornerVisible(const LayoutBox& box) const {
  // PaintLayerScrollableArea::ScrollCornerRect(). A box with scrollbars is a
  // scroll container, which can be resized.
  if (horizontal_ && vertical_) {
    return HorizontalHeight(box) > 0 && VerticalWidth(box) > 0;
  }
  return box.Style().HasResize() &&
         (HorizontalHeight(box) > 0 || VerticalWidth(box) > 0);
}

int Scrollbars::CustomThickness(const LayoutObject& source,
                                bool is_horizontal,
                                bool is_enabled,
                                const LayoutBox& box) const {
  const Document& document = box.GetDocument();
  Element& element = *source.GetElement();
  const ScrollbarState state{.is_horizontal = is_horizontal,
                             .is_enabled = is_enabled,
                             .is_corner_visible = IsCornerVisible(box)};
  const scoped_refptr<const ComputedStyle> style =
      document.GetStyleEngine()->StyleForScrollbar(element, state,
                                                   source.Style());
  if (style->DependsOnFontMetrics()) {
    element.GetStyleMarks().do_scrollbars_depend_on_fonts = true;
  }
  return style->Display() == EDisplay::kNone
             ? 0
             : ThicknessOfPart(*style, is_horizontal, document);
}

bool Scrollbars::UpdateThickness(const LayoutBox& box) {
  const bool did_horizontal_change =
      UpdateThickness(/*is_horizontal=*/true, box);
  const bool did_vertical_change =
      UpdateThickness(/*is_horizontal=*/false, box);
  return did_horizontal_change || did_vertical_change;
}

bool Scrollbars::UpdateThickness(bool is_horizontal, const LayoutBox& box) {
  Bar* const bar = (is_horizontal ? horizontal_ : vertical_).get();
  // One whose source is gone is outdated, which RemoveOutdated() finds.
  if (!bar || !bar->is_custom || !bar->style_source) {
    return false;
  }
  const int thickness =
      CustomThickness(*bar->style_source, is_horizontal, bar->is_enabled, box);
  return std::exchange(bar->custom_thickness, thickness) != thickness;
}

void Scrollbars::UpdateEnabled(const LayoutBox& box) {
  // One that is frozen keeps its style too.
  if (horizontal_ && horizontal_->is_custom && !IsHorizontalFrozen()) {
    const bool is_enabled = HasHorizontalOverflow(box);
    if (std::exchange(horizontal_->is_enabled, is_enabled) != is_enabled) {
      UpdateThickness(/*is_horizontal=*/true, box);
    }
  }
  if (vertical_ && vertical_->is_custom && !IsVerticalFrozen()) {
    const bool is_enabled = HasVerticalOverflow(box);
    if (std::exchange(vertical_->is_enabled, is_enabled) != is_enabled) {
      UpdateThickness(/*is_horizontal=*/false, box);
    }
  }
}

int Scrollbars::ComputeGutterThickness(const LayoutBox& box) const {
  const bool is_horizontal = !box.IsHorizontalWritingMode();
  if (const Bar* const bar = (is_horizontal ? horizontal_ : vertical_).get()) {
    return ThicknessOf(bar, box);
  }
  const LayoutObject& source = StyleSourceOf(box);
  return IsCustomBy(source)
             ? CustomThickness(source, is_horizontal, /*is_enabled=*/true, box)
             : Thickness(box);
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
  if (!horizontal_ && !vertical_) {
    return false;
  }
  const LayoutObject& source = StyleSourceOf(box);
  const bool needs_custom = IsCustomBy(source);
  const EScrollbarWidth width = source.Style().ScrollbarWidth();
  const auto is_outdated = [&](const std::unique_ptr<Bar>& bar) {
    return bar && (bar->is_custom != needs_custom ||
                   bar->style_source.Get() != &source ||
                   (!needs_custom && bar->width != width));
  };
  if (!is_outdated(horizontal_) && !is_outdated(vertical_)) {
    return false;
  }
  // Frozen or not.
  horizontal_.reset();
  vertical_.reset();
  return true;
}

bool Scrollbars::Set(bool has_horizontal,
                     bool has_vertical,
                     const LayoutBox& box) {
  const bool did_horizontal_change =
      SetOne(/*is_horizontal=*/true, has_horizontal, box);
  const bool did_vertical_change =
      SetOne(/*is_horizontal=*/false, has_vertical, box);
  return did_horizontal_change || did_vertical_change;
}

bool Scrollbars::SetOne(bool is_horizontal,
                        bool is_there,
                        const LayoutBox& box) {
  std::unique_ptr<Bar>& bar = is_horizontal ? horizontal_ : vertical_;
  if ((is_horizontal ? IsHorizontalFrozen() : IsVerticalFrozen()) ||
      is_there == !!bar) {
    return false;
  }
  bar = is_there ? std::make_unique<Bar>(StyleSourceOf(box)) : nullptr;
  // The corner may come or go with it, which the other's style can go by.
  return UpdateThickness(box);
}

bool Scrollbars::IsHorizontalFrozen() const {
  return is_freeze_root_ ? is_horizontal_frozen_ : g_freeze_scopes > 0;
}

bool Scrollbars::IsVerticalFrozen() const {
  return is_freeze_root_ ? is_vertical_frozen_ : g_freeze_scopes > 0;
}

}  // namespace mitto
