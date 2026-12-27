// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The part of a drop-down <select> that shows the label of its option, as
// Blink's MenuListInnerElement has it, and the room that Chrome's theme leaves
// around that label.
//
// Upstream:
// third_party/blink/renderer/core/html/forms/menu_list_inner_element.h
// Upstream:
// third_party/blink/renderer/core/html/forms/menu_list_inner_element.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme_default.cc

#ifndef MITTO_DOM_MENU_LIST_INNER_ELEMENT_H_
#define MITTO_DOM_MENU_LIST_INNER_ELEMENT_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/html_div_element.h"

namespace mitto {

class ComputedStyle;
class Document;
class StyleEngine;

// LayoutTheme::PopupInternalPaddingStart() and its kin, for a drop-down in
// `document` with the style `style`, in layout's pixels: what is around the
// label, where the arrow is at its end. None without the theme's look.
struct MenuListPadding {
  int inline_start = 0;
  int inline_end = 0;
  int block_start = 0;
  int block_end = 0;
};
MenuListPadding MenuListPaddingOf(const Document& document,
                                  const ComputedStyle& style);

class MenuListInnerElement final : public HTMLDivElement {
 public:
  static MenuListInnerElement* Create(Document& document);

  explicit MenuListInnerElement(Document& document);

  // Element: what the select's style gives, unless the select has the look
  // that only CSS gives it. Blink also takes the direction of the option that
  // it shows, which moves the label alone, and no page can see where it is.
  scoped_refptr<const ComputedStyle> CustomStyleForLayoutObject(
      StyleEngine& engine) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_MENU_LIST_INNER_ELEMENT_H_
