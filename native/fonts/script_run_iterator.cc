// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/script_run_iterator.cc

#include "mitto/fonts/script_run_iterator.h"

#include <algorithm>
#include <utility>

#include "base/check_op.h"
#include "base/no_destructor.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

namespace {

using UScriptCodeList = ScriptRunIterator::UScriptCodeList;

// The most scripts that Unicode gives a character, as Blink counts them.
constexpr size_t kMaxUnicodeScriptExtensions = 23;

// Limit max brackets so that the bracket tracking buffer does not grow
// excessively large when processing long runs of text.
constexpr size_t kMaxBrackets = 32;

constexpr UChar32 kLeftCornerBracket = 0x300C;

// UScriptCode and OpenType script are not 1:1; specifically, both Hiragana and
// Katakana map to 'kana' in OpenType. They will be mapped correctly in
// HarfBuzz, but normalizing earlier helps to reduce splitting runs between
// these scripts.
// https://docs.microsoft.com/en-us/typography/opentype/spec/scripttags
UScriptCode GetScriptForOpenType(UChar32 ch, UErrorCode* status) {
  const UScriptCode script = uscript_getScript(ch, status);
  if (U_SUCCESS(*status) &&
      (script == USCRIPT_KATAKANA || script == USCRIPT_KATAKANA_OR_HIRAGANA)) {
    return USCRIPT_HIRAGANA;
  }
  return script;
}

bool IsHanScript(UScriptCode script) {
  return script == USCRIPT_HAN || script == USCRIPT_HIRAGANA ||
         script == USCRIPT_BOPOMOFO;
}

// Sets `list` to the scripts that Unicode gives a character beside its own, or
// to none if it has none or ICU does not tell them.
void GetScriptExtensions(UChar32 ch, UScriptCodeList& list) {
  UErrorCode status = U_ZERO_ERROR;
  list.resize(kMaxUnicodeScriptExtensions);
  const int32_t count = uscript_getScriptExtensions(
      ch, list.data(), static_cast<int32_t>(list.size()), &status);
  if (status == U_BUFFER_OVERFLOW_ERROR) {
    // Allow this, we'll just use what we have.
    return;
  }
  list.resize(U_SUCCESS(status) ? static_cast<size_t>(count) : 0);
}

// This function updates the script list to the Han ideographic-based scripts if
// the East Asian Width property[1] indicates it is an East Asian character.
//
// Most East Asian punctuation characters have East Asian scripts in the script
// extensions. However, not all of them are so. For example, when they are
// halfwidth/fullwidth forms, they must have the same properties as their
// canonical equivalent[2] code points that are not East Asian. Such code points
// can split runs in the middle of consecutive CJK punctuation characters when
// they are preceded by non-CJK characters, and prevent applying font features
// to consecutive CJK punctuation characters.
//
// [1]: https://www.unicode.org/reports/tr11/
// [2]: https://unicode.org/reports/tr15/#Canon_Compat_Equivalence
void FixScriptsByEastAsianWidth(UChar32 ch, UScriptCodeList& set) {
  // Replace the list only if it is the `COMMON` script. If `COMMON`, there
  // should be only one entry.
  DCHECK(!set.empty());
  if (set.size() > 1 || set.front() != USCRIPT_COMMON) {
    return;
  }

  // It's an East Asian character when the EAW property is W, F, or H.
  // https://www.unicode.org/reports/tr11/#Set_Relations
  const int32_t width = u_getIntPropertyValue(ch, UCHAR_EAST_ASIAN_WIDTH);
  if (width == U_EA_WIDE || width == U_EA_FULLWIDTH ||
      width == U_EA_HALFWIDTH) {
    // Replace the list with the list of Han ideographic scripts, as seen for
    // U+300C in https://www.unicode.org/Public/UNIDATA/ScriptExtensions.txt.
    static const base::NoDestructor<UScriptCodeList> han_scripts([] {
      UScriptCodeList scripts;
      GetScriptExtensions(kLeftCornerBracket, scripts);
      return scripts;
    }());
    CHECK(!han_scripts->empty());
    set = *han_scripts;
  }
}

// Sets `scripts` to those of a character in a certain priority order, which is
// essential for MergeSets() to work correctly: its own, and those that Unicode
// extends it with. The list keeps its memory from one character to the next.
void GetScripts(UChar32 ch, UScriptCodeList& scripts) {
  UErrorCode status = U_ZERO_ERROR;
  const UScriptCode primary_script = GetScriptForOpenType(ch, &status);
  if (primary_script == USCRIPT_HIRAGANA && U_SUCCESS(status)) {
    // Collapse all hana into one category (see GetScriptForOpenType()). All
    // hana have only a single script extension, namely itself.
    scripts.assign(1, primary_script);
    return;
  }

  // GetScriptExtensions() does not need to be collated to USCRIPT_HIRAGANA
  // because when ScriptExtensions contains Kana, it contains Hira as well, and
  // Hira is always before Kana.
  GetScriptExtensions(ch, scripts);
  if (scripts.empty() || primary_script == scripts.front()) {
    // Only one script (might be common or inherited -- these are never in
    // the extensions unless they're the only script), or extensions are in
    // priority order already.
    return;
  }

  if (primary_script != USCRIPT_INHERITED && primary_script != USCRIPT_COMMON &&
      primary_script != USCRIPT_INVALID_CODE) {
    // Not common or primary, with extensions that are not in order. We know
    // the primary, so we insert it at the front and swap the previous front
    // to somewhere else in the list.
    const auto found = std::ranges::find(scripts, primary_script);
    if (found == scripts.end()) {
      scripts.push_back(primary_script);
      std::swap(scripts.front(), scripts.back());
    } else {
      std::swap(scripts.front(), *found);
    }
    return;
  }

  if (primary_script == USCRIPT_COMMON) {
    if (scripts.size() == 1) {
      // Common with a preferred script. Keep common at head.
      scripts.insert(scripts.begin(), primary_script);
      return;
    }

    // Ignore common. Find the preferred script of the multiple scripts that
    // remain, and ensure it is at the head. Just keep swapping them in,
    // there aren't likely to be many.
    for (size_t i = 1; i < scripts.size(); ++i) {
      if (scripts[0] == USCRIPT_LATIN || scripts[i] < scripts[0]) {
        std::swap(scripts[0], scripts[i]);
      }
    }
    return;
  }

  // The primary is inherited, and there are other scripts. Put inherited at
  // the front, the true primary next, and then the others in random order.
  scripts.push_back(scripts.front());
  scripts.front() = primary_script;
  for (size_t i = 2; i < scripts.size(); ++i) {
    if (scripts[1] == USCRIPT_LATIN || scripts[i] < scripts[1]) {
      std::swap(scripts[1], scripts[i]);
    }
  }
}

}  // namespace

ScriptRunIterator::ScriptRunIterator(std::u16string_view text) : text_(text) {
  DCHECK(!text.empty());
  // Priming the current_set_ with USCRIPT_COMMON here so that the first
  // resolution between current_set_ and next_set_ in MergeSets() leads to
  // choosing the script of the first consumed character.
  current_set_.push_back(USCRIPT_COMMON);
  U16_NEXT(text_, ahead_pos_, length(), ahead_character_);
  GetScripts(ahead_character_, ahead_set_);
}

ScriptRunIterator::~ScriptRunIterator() = default;

// Blink skips the characters that cannot change the run once its script is
// known, which is only faster.
bool ScriptRunIterator::Consume(uint32_t* limit, UScriptCode* script) {
  if (current_set_.empty()) {
    return false;
  }

  uint32_t pos;
  UChar32 ch;
  while (Fetch(&pos, &ch)) {
    const int32_t paired_type =
        u_getIntPropertyValue(ch, UCHAR_BIDI_PAIRED_BRACKET_TYPE);
    if (paired_type == U_BPT_OPEN) {
      OpenBracket(ch);
    } else if (paired_type == U_BPT_CLOSE) {
      CloseBracket(ch);
    }
    if (!MergeSets()) {
      *limit = pos;
      *script = ResolveCurrentScript();
      // If the current character is an open bracket, do not assign the resolved
      // script to it yet because it will belong to the next run.
      FixupStack(*script, /*exclude_last=*/paired_type == U_BPT_OPEN);
      current_set_ = next_set_;
      return true;
    }
  }

  *limit = length();
  *script = ResolveCurrentScript();
  current_set_.clear();
  return true;
}

void ScriptRunIterator::OpenBracket(UChar32 ch) {
  if (brackets_.size() == kMaxBrackets) {
    brackets_.pop_front();
    if (brackets_fixup_depth_ == kMaxBrackets) {
      --brackets_fixup_depth_;
    }
  }
  FixScriptsByEastAsianWidth(ch, next_set_);
  brackets_.push_back({ch, USCRIPT_COMMON});
  ++brackets_fixup_depth_;
}

void ScriptRunIterator::CloseBracket(UChar32 ch) {
  const UChar32 target = u_getBidiPairedBracket(ch);
  const auto found = std::find_if(
      brackets_.rbegin(), brackets_.rend(),
      [target](const BracketRec& rec) { return rec.ch == target; });
  if (found == brackets_.rend()) {
    // leave stack alone, no match
    return;
  }
  // Have a match, use open paren's resolved script.
  UScriptCode script = found->script;
  // Han languages are multi-scripts, and there are font features that apply to
  // consecutive punctuation characters.
  // When encountering a closing bracket do not insist on the closing bracket
  // getting assigned the same script as the opening bracket if current_set_
  // provides an option to resolve to any other possible Han script as well,
  // which avoids breaking the run.
  if (IsHanScript(script)) {
    const auto han_script = std::ranges::find_if(current_set_, IsHanScript);
    if (han_script != current_set_.end()) {
      script = *han_script;
    }
  }
  if (script != USCRIPT_COMMON) {
    next_set_ = {script};
  }

  // And pop stack to this point.
  const size_t popped =
      static_cast<size_t>(std::distance(brackets_.rbegin(), found));
  brackets_.erase(brackets_.end() - static_cast<ptrdiff_t>(popped),
                  brackets_.end());
  brackets_fixup_depth_ -= std::min(brackets_fixup_depth_, popped);
}

// Keep items in current_set_ that are in next_set_.
//
// If the sets are disjoint, return false and leave current_set_ unchanged. Else
// return true and make current set the intersection. Make sure to maintain
// current priority script as priority if it remains, else retain next priority
// script if it remains.
//
// Also maintain a common preferred script.  If current and next are both
// common, and there is no common preferred script and next has a preferred
// script, set the common preferred script to that of next.
bool ScriptRunIterator::MergeSets() {
  if (next_set_.empty() || current_set_.empty()) {
    return false;
  }

  UScriptCode priority_script = current_set_.front();

  // If next is common or inherited, the only thing that might change
  // is the common preferred script.
  if (next_set_.front() <= USCRIPT_INHERITED) {
    if (next_set_.size() == 2 && priority_script <= USCRIPT_INHERITED &&
        common_preferred_ == USCRIPT_COMMON) {
      common_preferred_ = next_set_[1];
    }
    return true;
  }

  // If current is common or inherited, use the next script set.
  if (priority_script <= USCRIPT_INHERITED) {
    current_set_ = next_set_;
    return true;
  }

  // Neither is common or inherited. If current is a singleton,
  // just see if it exists in the next set. This is the common case.
  bool have_priority = std::ranges::contains(next_set_, priority_script);
  if (current_set_.size() == 1) {
    return have_priority;
  }

  // Establish the priority script, if we have one. First try current priority
  // script, then next's. Of the current scripts but the first, which was looked
  // for already, those remain that occur in the next ones that are left.
  const auto current_rest =
      std::ranges::subrange(current_set_.begin() + 1, current_set_.end());
  auto next_it = next_set_.begin();
  if (!have_priority) {
    priority_script = *next_it++;
    have_priority = std::ranges::contains(current_rest, priority_script);
  }
  UScriptCodeList merged;
  if (have_priority) {
    merged.push_back(priority_script);
  }
  for (const UScriptCode script : current_rest) {
    if (std::find(next_it, next_set_.end(), script) != next_set_.end()) {
      merged.push_back(script);
    }
  }

  // Only change current if the run continues.
  if (merged.empty()) {
    return false;
  }
  current_set_ = std::move(merged);
  return true;
}

// When we hit the end of the run, and resolve the script, we now know the
// resolved script of any open bracket that was pushed on the stack since
// the start of the run. Fixup depth records how many of these there
// were. We've maintained this count during pushes, and taken care to
// adjust it if the stack got overfull and open brackets were pushed off
// the bottom. This sets the script of the fixup_depth topmost entries of the
// stack to the resolved script.
void ScriptRunIterator::FixupStack(UScriptCode resolved_script,
                                   bool exclude_last) {
  size_t count = brackets_fixup_depth_;
  if (count == 0) {
    return;
  }
  CHECK_LE(count, brackets_.size());
  auto it = brackets_.rbegin();
  // Do not assign the script to the last one if |exclude_last|.
  if (exclude_last) {
    ++it;
    --count;
    brackets_fixup_depth_ = 1;
  } else {
    brackets_fixup_depth_ = 0;
  }
  for (; count; ++it, --count) {
    it->script = resolved_script;
  }
}

bool ScriptRunIterator::Fetch(uint32_t* pos, UChar32* ch) {
  if (ahead_pos_ > length()) {
    return false;
  }
  *pos = ahead_pos_ - static_cast<uint32_t>(U16_LENGTH(ahead_character_));
  *ch = ahead_character_;

  std::swap(next_set_, ahead_set_);
  if (ahead_pos_ == length()) {
    // No more data to fetch, but last character still needs to be processed.
    // Advance ahead_pos_ so that next time we will know this has been done.
    ahead_pos_++;
    return true;
  }

  return FetchNextCharacter();
}

bool ScriptRunIterator::FetchNextCharacter() {
  U16_NEXT(text_, ahead_pos_, length(), ahead_character_);

  GetScripts(ahead_character_, ahead_set_);
  if (ahead_set_.empty()) {
    // No scripts for this character, so we just terminate processing this text.
    return false;
  }
  if (ahead_set_.front() == USCRIPT_INHERITED && ahead_set_.size() > 1) {
    if (next_set_.front() == USCRIPT_COMMON) {
      // Overwrite the next set with the non-inherited portion of the set.
      next_set_.assign(ahead_set_.begin() + 1, ahead_set_.end());
    }
    // Discard the remaining values, we'll inherit.
    ahead_set_.resize(1);
  }
  return true;
}

UScriptCode ScriptRunIterator::ResolveCurrentScript() const {
  const UScriptCode result = current_set_.front();
  return result == USCRIPT_COMMON ? common_preferred_ : result;
}

}  // namespace mitto::fonts
