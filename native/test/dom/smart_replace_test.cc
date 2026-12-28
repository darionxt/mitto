#include "mitto/dom/smart_replace.h"

#include <string_view>

#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

bool AllExempt(std::u16string_view characters, bool is_previous_character) {
  for (const char16_t character : characters) {
    if (!IsCharacterSmartReplaceExempt(character, is_previous_character)) {
      return false;
    }
  }
  return true;
}

// A word goes right behind an opening bracket, and right before a closing one.
TEST(SmartReplaceTest, Punctuation) {
  EXPECT_TRUE(AllExempt(u"([\"'#$/-`{", /*is_previous_character=*/true));
  EXPECT_TRUE(AllExempt(u")].,;:?'!\"%*-/}", /*is_previous_character=*/false));
  EXPECT_FALSE(IsCharacterSmartReplaceExempt(u')', true));
  EXPECT_FALSE(IsCharacterSmartReplaceExempt(u'.', true));
  EXPECT_FALSE(IsCharacterSmartReplaceExempt(u'$', false));
  // Each character of punctuation counts behind a word, but not before it.
  EXPECT_TRUE(IsCharacterSmartReplaceExempt(u'(', false));
  EXPECT_TRUE(IsCharacterSmartReplaceExempt(u'\u2026', false));
  EXPECT_FALSE(IsCharacterSmartReplaceExempt(u'\u2026', true));
}

TEST(SmartReplaceTest, LettersAndSpaces) {
  for (const bool is_previous_character : {false, true}) {
    EXPECT_FALSE(IsCharacterSmartReplaceExempt(u'a', is_previous_character));
    EXPECT_FALSE(IsCharacterSmartReplaceExempt(u'7', is_previous_character));
    EXPECT_FALSE(IsCharacterSmartReplaceExempt(0, is_previous_character));
    EXPECT_TRUE(AllExempt(u" \t\n\u0085\u3000", is_previous_character));
  }
}

// Text without spaces between its words gets none.
TEST(SmartReplaceTest, CjkText) {
  for (const bool is_previous_character : {false, true}) {
    EXPECT_TRUE(AllExempt(u"\u4E2D\u3042\uAC00\uFF21", is_previous_character));
    EXPECT_TRUE(IsCharacterSmartReplaceExempt(0x20000, is_previous_character));
    EXPECT_FALSE(IsCharacterSmartReplaceExempt(0x1F600, is_previous_character));
  }
}

}  // namespace

}  // namespace mitto
