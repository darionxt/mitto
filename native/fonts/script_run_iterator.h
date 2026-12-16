// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/script_run_iterator.h

#ifndef MITTO_FONTS_SCRIPT_RUN_ITERATOR_H_
#define MITTO_FONTS_SCRIPT_RUN_ITERATOR_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/containers/circular_deque.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

// Segments text into runs of one script. A character that many scripts share
// goes with the text around it, and a closing bracket with its opening one.
class ScriptRunIterator {
 public:
  // `text` outlives the iterator, and is not empty.
  explicit ScriptRunIterator(std::u16string_view text);

  ScriptRunIterator(const ScriptRunIterator&) = delete;
  ScriptRunIterator& operator=(const ScriptRunIterator&) = delete;

  ~ScriptRunIterator();

  // Gives where the next run ends, and its script. False at the text's end.
  bool Consume(uint32_t* limit, UScriptCode* script);

  using UScriptCodeList = std::vector<UScriptCode>;

 private:
  struct BracketRec {
    UChar32 ch;
    UScriptCode script;
  };
  void OpenBracket(UChar32 ch);
  void CloseBracket(UChar32 ch);
  bool MergeSets();
  void FixupStack(UScriptCode resolved_script, bool exclude_last);
  bool Fetch(uint32_t* pos, UChar32* ch);
  bool FetchNextCharacter();

  UScriptCode ResolveCurrentScript() const;

  uint32_t length() const { return static_cast<uint32_t>(text_.size()); }

  const std::u16string_view text_;

  base::circular_deque<BracketRec> brackets_;
  size_t brackets_fixup_depth_ = 0;

  UScriptCodeList current_set_;
  UScriptCodeList next_set_;
  UScriptCodeList ahead_set_;

  // The initial value of ahead_character_ is not used.
  UChar32 ahead_character_ = 0;
  uint32_t ahead_pos_ = 0;

  UScriptCode common_preferred_ = USCRIPT_COMMON;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SCRIPT_RUN_ITERATOR_H_
