// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The option that letters typed into a select find.
//
// Upstream: third_party/blink/renderer/core/html/forms/type_ahead_test.cc

#include "mitto/dom/type_ahead.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr std::u16string_view kOptions =
    u"<select id=s><option>aa<option>ab<option>ba<option>bb</select>";

// The keypress of `character`, `milliseconds` after a time that all share.
KeyboardEvent* KeyPress(char16_t character, int milliseconds) {
  bindings::KeyboardEventInit init;
  init.char_code = character;
  KeyboardEvent* const event = KeyboardEvent::Create(u"keypress", init);
  event->SetPlatformTimeStamp(base::TimeTicks() +
                              base::Milliseconds(milliseconds));
  return event;
}

const HTMLSelectElement& SelectOf(const StyledDocument& document) {
  return static_cast<const HTMLSelectElement&>(document.ById(u"s"));
}

TEST(TypeAheadTest, HasActiveSessionAtStart) {
  // For the heap that the event is in.
  const StyledDocument document(kOptions);
  const TypeAhead type_ahead;
  EXPECT_FALSE(type_ahead.HasActiveSession(*KeyPress(' ', 500)));
}

TEST(TypeAheadTest, HasActiveSessionAfterHandleEvent) {
  const StyledDocument document(kOptions);
  TypeAhead type_ahead;
  KeyboardEvent* const event = KeyPress(' ', 500);
  type_ahead.HandleEvent(*event, SelectOf(document));

  // A session should now be in progress.
  EXPECT_TRUE(type_ahead.HasActiveSession(*event));
  // Should still be active after 1 second elapses.
  EXPECT_TRUE(type_ahead.HasActiveSession(*KeyPress(' ', 1500)));
  // But more than 1 second should be considered inactive.
  EXPECT_FALSE(type_ahead.HasActiveSession(*KeyPress(' ', 1501)));
}

TEST(TypeAheadTest, HasActiveSessionAfterResetSession) {
  const StyledDocument document(kOptions);
  TypeAhead type_ahead;
  KeyboardEvent* const event = KeyPress(' ', 500);
  type_ahead.HandleEvent(*event, SelectOf(document));

  // A session should now be in progress.
  EXPECT_TRUE(type_ahead.HasActiveSession(*event));

  // But resetting it should make it go back to false.
  type_ahead.ResetSession();
  EXPECT_FALSE(type_ahead.HasActiveSession(*event));
}

// What follows has no test in Blink. The select's first option is selected all
// the time, as nothing here selects the one that is found.

TEST(TypeAheadTest, LettersWithinASecondAreOneWord) {
  const StyledDocument document(kOptions);
  TypeAhead type_ahead;
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('b', 0), SelectOf(document)), 2);
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('a', 1000), SelectOf(document)),
            2);
  // "bab" is no option's start.
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('b', 2000), SelectOf(document)),
            -1);
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('B', 3001), SelectOf(document)),
            2);
}

TEST(TypeAheadTest, OneLetterGoesOnFromTheSelectedOption) {
  const StyledDocument document(kOptions);
  TypeAhead type_ahead;
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('a', 0), SelectOf(document)), 1);
  // Again and again it stays the letter alone, not "aa".
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('a', 100), SelectOf(document)), 1);
}

TEST(TypeAheadTest, AccentsAndLeadingSpaceDoNotCount) {
  const StyledDocument document(
      u"<select id=s><option>x<option>&nbsp;\u00C9t\u00E9</select>");
  TypeAhead type_ahead;
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('e', 0), SelectOf(document)), 1);
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('t', 100), SelectOf(document)), 1);
  EXPECT_EQ(type_ahead.HandleEvent(*KeyPress('x', 200), SelectOf(document)),
            -1);
}

}  // namespace

}  // namespace mitto
