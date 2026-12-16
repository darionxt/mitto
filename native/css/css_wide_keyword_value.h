// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.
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
// Copyright 2014 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A CSS-wide keyword, which every property takes: inherit, initial, unset,
// revert, revert-layer or revert-rule. Blink has a class for each.
// https://drafts.csswg.org/css-cascade-5/#defaulting-keywords
//
// Upstream: third_party/blink/renderer/core/css/css_inherited_value.cc
// Upstream: third_party/blink/renderer/core/css/css_initial_value.cc
// Upstream: third_party/blink/renderer/core/css/css_unset_value.cc
// Upstream: third_party/blink/renderer/core/css/css_revert_value.cc
// Upstream: third_party/blink/renderer/core/css/css_revert_layer_value.cc
// Upstream: third_party/blink/renderer/core/css/css_revert_rule_value.cc

#ifndef MITTO_CSS_CSS_WIDE_KEYWORD_VALUE_H_
#define MITTO_CSS_CSS_WIDE_KEYWORD_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssWideKeywordValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.IsCssWideKeyword(); }

  // Whether `value_id` is one of the keywords above.
  static bool IsCssWideKeywordId(CssValueId value_id);

  explicit CssWideKeywordValue(CssValueId value_id);

  CssValueId value_id() const { return value_id_; }

  std::u16string CssText() const override;

 private:
  ~CssWideKeywordValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId value_id_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_WIDE_KEYWORD_VALUE_H_
