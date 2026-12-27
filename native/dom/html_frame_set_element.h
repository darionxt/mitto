// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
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
// The frameset element.
//
// Upstream: third_party/blink/renderer/core/html/html_frame_set_element.h
// Upstream: third_party/blink/renderer/core/html/html_frame_set_element.cc

#ifndef MITTO_DOM_HTML_FRAME_SET_ELEMENT_H_
#define MITTO_DOM_HTML_FRAME_SET_ELEMENT_H_

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/dom/html_dimension.h"
#include "mitto/dom/html_element.h"

namespace mitto {

class ComputedStyle;

class HTMLFrameSetElement final : public HTMLElement {
 public:
  static HTMLFrameSetElement* Create(Document& document);

  explicit HTMLFrameSetElement(Document& document);
  ~HTMLFrameSetElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Element's: `rows`, `cols`, `border` and `frameborder` lay out the frames.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  // Node: a frameset that a window's document gains takes the place of its
  // body, as the frameset is the body for the window, so the document does
  // what it does as a body comes (Document::WillInsertBody()).
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;

  // The rows and columns that the attributes give, or none for one of all.
  const std::vector<HtmlDimension>& RowLengths() const { return row_lengths_; }
  const std::vector<HtmlDimension>& ColumnLengths() const {
    return column_lengths_;
  }
  size_t TotalRows() const;
  size_t TotalColumns() const;
  // The thickness of the borders between its rows and columns, in the pixels of
  // the layout of `style`.
  int Border(const ComputedStyle& style) const;

 protected:
  void DidCloneAttributes() override;
  // HTMLElement's: the window's handlers of Blink's
  // HTMLFrameSetElement::ParseAttribute().
  std::u16string_view WindowEventNameForAttributeName(
      const QualifiedName& name) const override;

 private:
  // Takes what `value`, null for none, says, and returns whether the attribute
  // is one of the four.
  bool ParseLayoutAttribute(const QualifiedName& name,
                            const std::u16string* value);
  bool HasFrameBorder() const;
  // The frameset that this one is in, or null.
  const HTMLFrameSetElement* ParentFrameSet() const;

  std::vector<HtmlDimension> row_lengths_;
  std::vector<HtmlDimension> column_lengths_;
  std::optional<int> border_;
  std::optional<bool> frameborder_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FRAME_SET_ELEMENT_H_
