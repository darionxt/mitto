// Copyright (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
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
// The text of counter() or counters() in a `content`.
//
// Upstream: third_party/blink/renderer/core/layout/layout_counter.h
// Upstream: third_party/blink/renderer/core/layout/layout_counter.cc

#ifndef MITTO_LAYOUT_LAYOUT_COUNTER_H_
#define MITTO_LAYOUT_LAYOUT_COUNTER_H_

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_counter_content_value.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"

namespace mitto {

class CounterStyleMap;
class Document;

// Anonymous, and without text until UpdateCounter().
class LayoutCounter final : public LayoutText {
 public:
  LayoutCounter(Document& document,
                scoped_refptr<const CssCounterContentValue> counter);
  ~LayoutCounter() override;

  const char* GetName() const override;

  const CssCounterContentValue& Counter() const { return *counter_; }
  // Writes `values`, the innermost first, with the style that the counter names
  // out of `counter_styles`.
  void UpdateCounter(base::span<const int> values,
                     const CounterStyleMap& counter_styles);

 private:
  const scoped_refptr<const CssCounterContentValue> counter_;
};

template <>
struct DowncastTraits<LayoutCounter> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsCounter();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_COUNTER_H_
