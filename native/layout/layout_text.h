// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004-2009, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// A text in the box tree. It has the style of the box that it is in, and no
// width or height of its own: the lines of a block hold pieces of it.
//
// Upstream: third_party/blink/renderer/core/layout/layout_text.h
// Upstream: third_party/blink/renderer/core/layout/layout_text.cc

#ifndef MITTO_LAYOUT_LAYOUT_TEXT_H_
#define MITTO_LAYOUT_LAYOUT_TEXT_H_

#include <string>

#include "mitto/layout/layout_object.h"

namespace mitto {

class LayoutText : public LayoutObject {
 public:
  LayoutText(Node* node, std::u16string text);

  static LayoutText* CreateAnonymous(Document& document,
                                     scoped_refptr<const ComputedStyle> style,
                                     std::u16string text);

  const char* GetName() const override;

  const std::u16string& Text() const { return text_; }
  // Takes the node's new data.
  void SetText(std::u16string text);

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  std::u16string text_;
};

template <>
struct DowncastTraits<LayoutText> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsText(); }
};

// The line break of a <br>.
class LayoutBR final : public LayoutText {
 public:
  explicit LayoutBR(Node* node);

  const char* GetName() const override;
};

// The place of a <wbr>, where a line may end.
class LayoutWordBreak final : public LayoutText {
 public:
  explicit LayoutWordBreak(Node* node);

  const char* GetName() const override;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_TEXT_H_
