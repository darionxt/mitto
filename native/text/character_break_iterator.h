// Copyright (C) 2006 Lars Knoll <lars@trolltech.com>
// Copyright (C) 2007, 2011, 2012 Apple Inc. All rights reserved.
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
// Where one letter ends and the next starts, as a reader counts them.
//
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator.h

#ifndef MITTO_TEXT_CHARACTER_BREAK_ITERATOR_H_
#define MITTO_TEXT_CHARACTER_BREAK_ITERATOR_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "mitto/text/break_iterators.h"
#include "third_party/icu/source/common/unicode/brkiter.h"

namespace mitto::text {

inline constexpr int kTextBreakDone = icu::BreakIterator::DONE;

// Iterates over "extended grapheme clusters", as defined in UAX #29. Blink has
// a faster way for text of 8 bits a character, which gives the same.
class CharacterBreakIterator {
 public:
  // `text` outlives this.
  explicit CharacterBreakIterator(std::u16string_view text);
  ~CharacterBreakIterator();

  CharacterBreakIterator(const CharacterBreakIterator&) = delete;
  CharacterBreakIterator& operator=(const CharacterBreakIterator&) = delete;

  int Next();
  int Current() const;

  bool IsBreak(int offset) const;
  int Preceding(int offset) const;
  int Following(int offset) const;

 private:
  const PooledCharacterBreakIterator iterator_;
};

// Counts the number of grapheme clusters. A surrogate pair or a sequence
// of a non-combining character and following combining characters is
// counted as 1 grapheme cluster.
uint32_t NumGraphemeClusters(std::u16string_view text);

// Returns the number of code units that the next grapheme cluster is made of.
uint32_t LengthOfGraphemeCluster(std::u16string_view text, uint32_t offset = 0);

// Returns, for each character of `text`, the number of grapheme clusters that
// end before its own.
std::vector<uint32_t> GraphemesClusterList(std::u16string_view text);

}  // namespace mitto::text

#endif  // MITTO_TEXT_CHARACTER_BREAK_ITERATOR_H_
