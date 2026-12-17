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
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator.cc

#include "mitto/text/character_break_iterator.h"

#include <stddef.h>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"

namespace mitto::text {

CharacterBreakIterator::CharacterBreakIterator(std::u16string_view text)
    : iterator_(AcquireCharacterBreakIterator(text)) {}

CharacterBreakIterator::~CharacterBreakIterator() = default;

int CharacterBreakIterator::Next() {
  return iterator_->next();
}

int CharacterBreakIterator::Current() const {
  return iterator_->current();
}

bool CharacterBreakIterator::IsBreak(int offset) const {
  return iterator_->isBoundary(offset);
}

int CharacterBreakIterator::Preceding(int offset) const {
  return iterator_->preceding(offset);
}

int CharacterBreakIterator::Following(int offset) const {
  return iterator_->following(offset);
}

uint32_t NumGraphemeClusters(std::u16string_view text) {
  if (text.empty()) {
    return 0;
  }
  CharacterBreakIterator iterator(text);
  uint32_t count = 0;
  while (iterator.Next() != kTextBreakDone) {
    ++count;
  }
  return count;
}

uint32_t LengthOfGraphemeCluster(std::u16string_view text, uint32_t offset) {
  const uint32_t length = base::checked_cast<uint32_t>(text.size());
  CHECK_LE(offset, length);
  if (length - offset <= 1) {
    return length - offset;
  }
  const CharacterBreakIterator iterator(text);
  const int end = iterator.Following(base::checked_cast<int>(offset));
  return end == kTextBreakDone ? length - offset
                               : static_cast<uint32_t>(end) - offset;
}

std::vector<uint32_t> GraphemesClusterList(std::u16string_view text) {
  std::vector<uint32_t> graphemes(text.size());
  if (text.empty()) {
    return graphemes;
  }
  CharacterBreakIterator iterator(text);
  uint32_t count = 0;
  size_t pos = 0;
  for (int end = iterator.Next(); end != kTextBreakDone;
       end = iterator.Next()) {
    for (; pos < static_cast<size_t>(end); ++pos) {
      graphemes[pos] = count;
    }
    ++count;
  }
  return graphemes;
}

}  // namespace mitto::text
