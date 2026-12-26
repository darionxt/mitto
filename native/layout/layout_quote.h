// Copyright (C) 2011 Nokia Inc. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a quotation mark that `content` asks for, with the mark as a text
// in it. Which mark it is goes by the `quotes` of its style, or its language,
// and by how many quotes are open before it in the document, which BoxTree
// counts.
//
// Upstream: third_party/blink/renderer/core/layout/layout_quote.h
// Upstream: third_party/blink/renderer/core/layout/layout_quote.cc
// Upstream: third_party/blink/renderer/platform/text/layout_locale.cc

#ifndef MITTO_LAYOUT_LAYOUT_QUOTE_H_
#define MITTO_LAYOUT_LAYOUT_QUOTE_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/quotes_data.h"

namespace mitto {

class Document;
class LayoutTextFragment;

class LayoutQuote final : public LayoutInline {
 public:
  // `quote` is kOpenQuote, kCloseQuote, or one of the two that only count.
  LayoutQuote(Document& document, CssValueId quote);
  ~LayoutQuote() override;

  const char* GetName() const override;

  // How many quotes are open before it, and how many after it.
  void SetDepth(int depth);
  int GetNextDepth() const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  void UpdateText();
  // The child that holds its text: the rest of it where ::first-letter has
  // taken its first letter.
  LayoutTextFragment* FindFragmentChild() const;
  std::u16string ComputeText() const;
  scoped_refptr<const QuotesData> GetQuotesData() const;

  const CssValueId quote_;
  int depth_ = 0;
  // Null until it has a text.
  std::optional<std::u16string> text_;
};

template <>
struct DowncastTraits<LayoutQuote> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsQuote(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_QUOTE_H_
