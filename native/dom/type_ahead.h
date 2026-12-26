// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS'' AND
// ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
// LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
// OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// Finds the option whose text starts with what the user types into a select,
// as Blink's TypeAhead does: the letters that follow each other within a second
// are one word, and one letter again and again goes through the options that
// start with it.
//
// Upstream: third_party/blink/renderer/core/html/forms/type_ahead.cc
// Upstream: third_party/blink/renderer/core/html/forms/type_ahead.h

#ifndef MITTO_DOM_TYPE_AHEAD_H_
#define MITTO_DOM_TYPE_AHEAD_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "base/time/time.h"

namespace mitto {

class HTMLSelectElement;
class KeyboardEvent;

class TypeAhead {
 public:
  TypeAhead();
  TypeAhead(const TypeAhead&) = delete;
  TypeAhead& operator=(const TypeAhead&) = delete;
  ~TypeAhead();

  // Returns true if the provided event has the correct type, modifier keys, and
  // character to be used for typeahead.
  static bool ShouldHandleKeyboardEvent(const KeyboardEvent& keyboard_event);

  // Returns the index for the matching list item of `select`, or -1.
  int32_t HandleEvent(const KeyboardEvent& event,
                      const HTMLSelectElement& select);
  bool HasActiveSession(const KeyboardEvent& event) const;
  void ResetSession();

 private:
  std::optional<base::TimeTicks> last_type_time_;
  char16_t repeating_char_ = 0;
  std::u16string buffer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TYPE_AHEAD_H_
