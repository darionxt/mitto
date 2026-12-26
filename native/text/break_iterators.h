// Copyright (C) 2006 Lars Knoll <lars@trolltech.com>
// Copyright (C) 2007, 2011, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2007 Apple Inc. All rights reserved.
// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Google Inc.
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
// the Free Software Foundation, Inc., 59 Temple Place - Suite 330,
// Boston, MA 02111-1307, USA.
//
// ICU's break iterators, which cost much to make: each thread keeps those that
// it is done with.
//
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator.h
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator_icu.cc
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator_internal_icu.h
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator_internal_icu.cc
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator.h
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator.cc

#ifndef MITTO_TEXT_BREAK_ITERATORS_H_
#define MITTO_TEXT_BREAK_ITERATORS_H_

#include <memory>
#include <string>
#include <string_view>

#include "third_party/icu/source/common/unicode/brkiter.h"

namespace mitto::text {

// Give an iterator back to the thread's pool rather than delete it. The pool
// keeps line iterators by their locale.
struct ReturnLineBreakIterator {
  void operator()(icu::BreakIterator* iterator) const;
  std::string locale;
};
struct ReturnCharacterBreakIterator {
  void operator()(icu::BreakIterator* iterator) const;
};

using PooledLineBreakIterator =
    std::unique_ptr<icu::BreakIterator, ReturnLineBreakIterator>;
using PooledCharacterBreakIterator =
    std::unique_ptr<icu::BreakIterator, ReturnCharacterBreakIterator>;

// Iterators over `text`, which outlives them. Null if ICU fails.
//
// `locale` may hold keywords, and may come from a page: one that ICU does not
// take counts as none, for which the Persona's browser has English rules.
PooledLineBreakIterator AcquireLineBreakIterator(std::u16string_view text,
                                                 const std::string& locale);
PooledCharacterBreakIterator AcquireCharacterBreakIterator(
    std::u16string_view text);

// The thread's one iterator over words and its one over sentences, each good
// until the next call.
icu::BreakIterator* WordBreakIterator(std::u16string_view text);
icu::BreakIterator* SentenceBreakIterator(std::u16string_view text);

}  // namespace mitto::text

#endif  // MITTO_TEXT_BREAK_ITERATORS_H_
