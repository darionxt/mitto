// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_counter_content_value.cc

#include "mitto/css/css_counter_content_value.h"

#include <utility>

#include "mitto/css/css_serialization.h"

namespace mitto {

CssCounterContentValue::CssCounterContentValue(
    scoped_refptr<const CssCustomIdentValue> identifier,
    scoped_refptr<const CssValue> list_style,
    std::optional<std::u16string> separator)
    : CssValue(Type::kCounterContent),
      identifier_(std::move(identifier)),
      list_style_(std::move(list_style)),
      separator_(std::move(separator)) {}

CssCounterContentValue::~CssCounterContentValue() = default;

std::u16string CssCounterContentValue::CssText() const {
  const bool has_text = separator_ && !separator_->empty();
  std::u16string text = has_text ? u"counters(" : u"counter(";
  text += identifier_->CssText();
  if (has_text) {
    text += u", ";
    SerializeString(*separator_, text);
  }
  const auto* const name = DynamicTo<CssCustomIdentValue>(list_style_.get());
  if (!name || name->Value() != u"decimal") {
    text += u", " + list_style_->CssText();
  }
  return text + u')';
}

bool CssCounterContentValue::EqualsSameType(const CssValue& other) const {
  const auto& counter = To<CssCounterContentValue>(other);
  return *identifier_ == *counter.identifier_ &&
         *list_style_ == *counter.list_style_ &&
         separator_ == counter.separator_;
}

}  // namespace mitto
