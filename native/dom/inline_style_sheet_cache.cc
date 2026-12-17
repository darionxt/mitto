// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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

#include "mitto/dom/inline_style_sheet_cache.h"

#include <algorithm>
#include <utility>

#include "base/containers/span.h"
#include "base/hash/hash.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/dom/style_sheet_contents.h"

namespace mitto {

InlineStyleSheet::InlineStyleSheet(
    scoped_refptr<const CssParserContext> context)
    : context_(std::move(context)) {}

InlineStyleSheet::~InlineStyleSheet() = default;

void InlineStyleSheet::Trace(cppgc::Visitor* visitor) const {}

InlineStyleSheetCache::InlineStyleSheetCache() = default;

InlineStyleSheetCache::~InlineStyleSheetCache() = default;

InlineStyleSheet* InlineStyleSheetCache::Share(
    const StyleSheetContents& contents,
    std::u16string_view text) {
  // StyleSheetContents::IsCacheableForStyleElement().
  const StyleSheetRules& rules = contents.Rules();
  if (!contents.ParserContext() || !rules.starts_with_rule ||
      !rules.import_rules.empty()) {
    return nullptr;
  }
  if (sheets_.size() >= next_cleanup_size_) {
    std::erase_if(sheets_, [](const auto& sheet) { return !sheet.second; });
    next_cleanup_size_ = std::max<size_t>(64, 2 * sheets_.size());
  }
  cppgc::WeakPersistent<InlineStyleSheet>& cached =
      sheets_[base::FastHash(base::as_byte_span(text))];
  if (cached && !cached->is_changed() &&
      cached->context() == *contents.ParserContext()) {
    cached->set_is_used_again();
  } else {
    cached = bindings::MakeGarbageCollected<InlineStyleSheet>(
        contents.ParserContext());
  }
  return cached.Get();
}

}  // namespace mitto
