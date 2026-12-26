// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// counter() and counters() in the value of `content`:
// https://drafts.csswg.org/css-lists/#counter-functions
//
// Upstream: third_party/blink/renderer/core/css/css_counter_content_value.h

#ifndef MITTO_CSS_CSS_COUNTER_CONTENT_VALUE_H_
#define MITTO_CSS_CSS_COUNTER_CONTENT_VALUE_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssCounterContentValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kCounterContent;
  }

  // `list_style` is the name of a counter style or symbols(). counter() has no
  // `separator`. As Blink writes it, counters() with "" reads as counter() too.
  CssCounterContentValue(scoped_refptr<const CssCustomIdentValue> identifier,
                         scoped_refptr<const CssValue> list_style,
                         std::optional<std::u16string> separator);

  const CssCustomIdentValue& Identifier() const { return *identifier_; }
  const CssValue& ListStyle() const { return *list_style_; }
  const std::optional<std::u16string>& Separator() const { return separator_; }

  std::u16string CssText() const override;

 private:
  ~CssCounterContentValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssCustomIdentValue> identifier_;
  const scoped_refptr<const CssValue> list_style_;
  const std::optional<std::u16string> separator_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_COUNTER_CONTENT_VALUE_H_
