// Copyright (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_counter.cc

#include "mitto/layout/layout_counter.h"

#include <memory>
#include <string>
#include <utility>

#include "base/strings/strcat.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value.h"
#include "mitto/style/counter_style.h"
#include "mitto/style/counter_style_map.h"

namespace mitto {

LayoutCounter::LayoutCounter(
    Document& document,
    scoped_refptr<const CssCounterContentValue> counter)
    : LayoutText(nullptr, std::u16string()), counter_(std::move(counter)) {
  AddType(kCounter);
  SetDocumentForAnonymous(document);
}

LayoutCounter::~LayoutCounter() = default;

const char* LayoutCounter::GetName() const {
  return "LayoutCounter";
}

void LayoutCounter::UpdateCounter(base::span<const int> values,
                                  const CounterStyleMap& counter_styles) {
  std::unique_ptr<const CounterStyle> anonymous_style;
  const CounterStyle* style = nullptr;
  if (const auto* const symbols =
          DynamicTo<CssSymbolsValue>(&counter_->ListStyle())) {
    anonymous_style = CounterStyle::CreateAnonymous(*symbols);
    style = anonymous_style.get();
  } else {
    // Note: CSS3 spec doesn't allow 'none' but CSS2.1 allows it. We currently
    // allow it for backward compatibility.
    // See https://github.com/w3c/csswg-drafts/issues/5795 for details.
    const std::u16string& name =
        To<CssCustomIdentValue>(counter_->ListStyle()).Value();
    style = name == u"none" ? nullptr : &counter_styles.Find(name);
  }

  // GenerateCounterText(), which has the outermost counter first.
  std::u16string text;
  for (size_t i = 0; i < values.size(); ++i) {
    const std::u16string representation =
        style ? style->GenerateRepresentation(values[i]) : std::u16string();
    text = i ? base::StrCat({representation, *counter_->Separator(), text})
             : representation;
  }
  SetText(std::move(text));
  // IsDirectionalSymbolMarker(). A disc, say, is the character here.
  SetSymbol(style && style->Symbol() == SymbolMarker::kDisclosure
                ? SymbolMarker::kDisclosure
                : SymbolMarker::kNone);
}

}  // namespace mitto
