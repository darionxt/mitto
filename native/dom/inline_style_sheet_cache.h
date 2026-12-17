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
//
// The sheets of `style` elements that Blink shares, and what a change of one
// tells its element.
//
// Upstream: third_party/blink/renderer/core/css/style_engine.cc

#ifndef MITTO_DOM_INLINE_STYLE_SHEET_CACHE_H_
#define MITTO_DOM_INLINE_STYLE_SHEET_CACHE_H_

#include <stddef.h>

#include <map>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class StyleSheetContents;

// What Blink parses a `style` element's text into, which the elements of the
// same text share until a script changes the rules of one. Here each element
// has a sheet of its own (mitto/dom/style_sheet_contents.h), whose rules never
// change in place, and this stands for what they would share.
class InlineStyleSheet final
    : public cppgc::GarbageCollected<InlineStyleSheet> {
 public:
  explicit InlineStyleSheet(scoped_refptr<const CssParserContext> context);
  InlineStyleSheet(const InlineStyleSheet&) = delete;
  InlineStyleSheet& operator=(const InlineStyleSheet&) = delete;
  ~InlineStyleSheet();

  void Trace(cppgc::Visitor* visitor) const;

  const CssParserContext& context() const { return *context_; }

  // StyleSheetContents::IsUsedFromTextCache(): another element has taken it, so
  // that each changes a copy.
  bool is_used_again() const { return is_used_again_; }
  void set_is_used_again() { is_used_again_ = true; }
  // StyleSheetContents::IsMutable(): the one element that has it has changed
  // it, so that no other takes it.
  bool is_changed() const { return is_changed_; }
  void set_is_changed() { is_changed_ = true; }

 private:
  const scoped_refptr<const CssParserContext> context_;
  bool is_used_again_ = false;
  bool is_changed_ = false;
};

// StyleEngine::text_to_sheet_cache_, of a document.
class InlineStyleSheetCache {
 public:
  InlineStyleSheetCache();
  InlineStyleSheetCache(const InlineStyleSheetCache&) = delete;
  InlineStyleSheetCache& operator=(const InlineStyleSheetCache&) = delete;
  ~InlineStyleSheetCache();

  // FindStyleSheetContents() and AddStyleSheetContents(): what `contents`, just
  // parsed from `text`, shares with the sheets of that text before and after
  // it, or null for one that Blink does not keep: one with imports, or whose
  // text starts with no rule.
  InlineStyleSheet* Share(const StyleSheetContents& contents,
                          std::u16string_view text);

 private:
  // By the hash of the text, with which Blink too replaces a long one.
  std::map<size_t, cppgc::WeakPersistent<InlineStyleSheet>> sheets_;
  // How many sheets there are when those that are no more go next.
  size_t next_cleanup_size_ = 64;
};

}  // namespace mitto

#endif  // MITTO_DOM_INLINE_STYLE_SHEET_CACHE_H_
