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

#include "mitto/text/break_iterators.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/threading/thread_local.h"
#include "third_party/icu/source/common/unicode/locid.h"
#include "third_party/icu/source/common/unicode/utext.h"

namespace mitto::text {

namespace {

// Chrome's language, whose rules text without one takes.
icu::Locale DefaultLocale() {
  return icu::Locale("en-US");
}

struct Pools {
  static constexpr size_t kCapacity = 4;

  struct LineBreakIterator {
    std::string locale;
    std::unique_ptr<icu::BreakIterator> iterator;
  };

  std::vector<LineBreakIterator> line;
  // Where a letter ends goes by no locale.
  std::vector<std::unique_ptr<icu::BreakIterator>> character;
  std::unique_ptr<icu::BreakIterator> word;
  std::unique_ptr<icu::BreakIterator> sentence;
};

Pools& GetPools() {
  static base::NoDestructor<base::ThreadLocalOwnedPointer<Pools>> pools;
  if (!pools->Get()) {
    pools->Set(std::make_unique<Pools>());
  }
  return *pools->Get();
}

std::unique_ptr<icu::BreakIterator> CreateLineBreakIterator(
    const std::string& locale) {
  UErrorCode status = U_ZERO_ERROR;
  auto iterator = base::WrapUnique(icu::BreakIterator::createLineInstance(
      locale.empty() ? DefaultLocale() : icu::Locale(locale.c_str()), status));
  // locale comes from a web page and it can be invalid, leading ICU
  // to fail, in which case we fall back to the default locale.
  if (!locale.empty() && U_FAILURE(status)) {
    status = U_ZERO_ERROR;
    iterator = base::WrapUnique(
        icu::BreakIterator::createLineInstance(DefaultLocale(), status));
  }
  return U_SUCCESS(status) ? std::move(iterator) : nullptr;
}

bool SetText(icu::BreakIterator& iterator, std::u16string_view text) {
  UErrorCode status = U_ZERO_ERROR;
  UText utext = UTEXT_INITIALIZER;
  utext_openUChars(&utext, text.data(),
                   base::checked_cast<int64_t>(text.size()), &status);
  if (U_FAILURE(status)) {
    return false;
  }
  // The iterator copies what it is given, but not the characters.
  iterator.setText(&utext, status);
  utext_close(&utext);
  return U_SUCCESS(status);
}

}  // namespace

void ReturnLineBreakIterator::operator()(icu::BreakIterator* iterator) const {
  DCHECK(iterator);
  std::vector<Pools::LineBreakIterator>& pool = GetPools().line;
  if (pool.size() == Pools::kCapacity) {
    pool.erase(pool.begin());
  }
  pool.push_back({locale, base::WrapUnique(iterator)});
}

void ReturnCharacterBreakIterator::operator()(
    icu::BreakIterator* iterator) const {
  DCHECK(iterator);
  GetPools().character.push_back(base::WrapUnique(iterator));
}

PooledLineBreakIterator AcquireLineBreakIterator(std::u16string_view text,
                                                 const std::string& locale) {
  std::vector<Pools::LineBreakIterator>& pool = GetPools().line;
  const auto found =
      std::ranges::find(pool, locale, &Pools::LineBreakIterator::locale);
  std::unique_ptr<icu::BreakIterator> made;
  if (found != pool.end()) {
    made = std::move(found->iterator);
    pool.erase(found);
  } else {
    made = CreateLineBreakIterator(locale);
  }
  PooledLineBreakIterator iterator(made.release(), {.locale = locale});
  if (!iterator || !SetText(*iterator, text)) {
    return nullptr;
  }
  return iterator;
}

PooledCharacterBreakIterator AcquireCharacterBreakIterator(
    std::u16string_view text) {
  std::vector<std::unique_ptr<icu::BreakIterator>>& pool = GetPools().character;
  std::unique_ptr<icu::BreakIterator> made;
  if (!pool.empty()) {
    made = std::move(pool.back());
    pool.pop_back();
  } else {
    UErrorCode status = U_ZERO_ERROR;
    made = base::WrapUnique(
        icu::BreakIterator::createCharacterInstance(DefaultLocale(), status));
    CHECK(U_SUCCESS(status) && made);
  }
  PooledCharacterBreakIterator iterator(made.release());
  CHECK(SetText(*iterator, text));
  return iterator;
}

icu::BreakIterator* WordBreakIterator(std::u16string_view text) {
  std::unique_ptr<icu::BreakIterator>& word = GetPools().word;
  if (!word) {
    UErrorCode status = U_ZERO_ERROR;
    word = base::WrapUnique(
        icu::BreakIterator::createWordInstance(DefaultLocale(), status));
    CHECK(U_SUCCESS(status) && word);
  }
  CHECK(SetText(*word, text));
  return word.get();
}

icu::BreakIterator* SentenceBreakIterator(std::u16string_view text) {
  std::unique_ptr<icu::BreakIterator>& sentence = GetPools().sentence;
  if (!sentence) {
    UErrorCode status = U_ZERO_ERROR;
    sentence = base::WrapUnique(
        icu::BreakIterator::createSentenceInstance(DefaultLocale(), status));
    CHECK(U_SUCCESS(status) && sentence);
  }
  CHECK(SetText(*sentence, text));
  return sentence.get();
}

}  // namespace mitto::text
