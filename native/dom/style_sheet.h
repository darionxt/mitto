// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2008, 2012 Apple Inc. All rights reserved.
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
// StyleSheet, the interface of every style sheet.
//
// Upstream: third_party/blink/renderer/core/css/style_sheet.h

#ifndef MITTO_DOM_STYLE_SHEET_H_
#define MITTO_DOM_STYLE_SHEET_H_

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class MediaList;
class Node;

// https://drafts.csswg.org/cssom/#the-stylesheet-interface
class StyleSheet : public bindings::ScriptWrappable {
 public:
  virtual std::u16string Type() const = 0;
  virtual std::optional<std::u16string> Href() const = 0;
  virtual Node* OwnerNode() const = 0;
  virtual StyleSheet* ParentStyleSheet() const = 0;
  virtual std::optional<std::u16string> Title() const = 0;
  virtual MediaList* Media() = 0;
  virtual bool Disabled() const = 0;
  virtual void SetDisabled(bool disabled) = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_SHEET_H_
