// The messages that a Machine's keyboard makes of a caller's keys, what the
// library and the Page program let through of an input that holds them, and how
// long a key activates a page. What a page sees of the keys is the Page tests'
// (tests/test_page_keyboard.py), which hold them to Chrome's Baselines.

#include "mitto/dom/machine_keyboard.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/time/time_override.h"
#include "mitto/dom/user_activation_state.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/input_messages.h"
#include "mitto/message_coding.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr uint32_t kA = 0x070004;
constexpr uint32_t kM = 0x070010;
constexpr uint32_t k1 = 0x07001E;
constexpr uint32_t kEnter = 0x070028;
constexpr uint32_t kCapsLock = 0x070039;
constexpr uint32_t kNumLock = 0x070053;
constexpr uint32_t kNumpad1 = 0x070059;
constexpr uint32_t kControlLeft = 0x0700E0;
constexpr uint32_t kShiftLeft = 0x0700E1;
constexpr uint32_t kAltLeft = 0x0700E2;

// "down KeyA a 65" and so on: an event's type, code, key, key code, text and
// what else is not as it is for a letter alone.
std::string Describe(const WebKeyboardEvent& event) {
  std::string text;
  switch (event.type) {
    case WebKeyboardEvent::Type::kRawKeyDown:
      text = "down ";
      break;
    case WebKeyboardEvent::Type::kKeyUp:
      text = "up ";
      break;
    case WebKeyboardEvent::Type::kChar:
      text = "char ";
      break;
  }
  base::StrAppend(
      &text, {base::UTF16ToUTF8(event.code), " ", base::UTF16ToUTF8(event.key),
              " ", base::NumberToString(event.windows_key_code)});
  for (const char16_t unit : event.text) {
    base::StrAppend(&text, {" U+", base::NumberToString(unit)});
  }
  const struct {
    uint32_t bit;
    std::string_view name;
  } kNames[] = {
      {WebInputEvent::kShiftKey, " shift"},
      {WebInputEvent::kControlKey, " control"},
      {WebInputEvent::kAltKey, " alt"},
      {WebInputEvent::kCapsLockOn, " caps"},
      {WebInputEvent::kNumLockOn, " num"},
      {WebInputEvent::kIsAutoRepeat, " repeat"},
      {WebInputEvent::kIsLeft, " left"},
      {WebInputEvent::kIsKeyPad, " pad"},
  };
  for (const auto& [bit, name] : kNames) {
    if (event.modifiers & bit) {
      text += name;
    }
  }
  if (event.is_system_key) {
    text += " system";
  }
  return text;
}

std::string Play(MachineKeyboard& keyboard, const KeyStroke& stroke) {
  std::string text;
  for (const WebKeyboardEvent& event : keyboard.Play(stroke)) {
    base::StrAppend(&text, {text.empty() ? "" : ", ", Describe(event)});
  }
  return text;
}

std::string Press(MachineKeyboard& keyboard, uint32_t usage) {
  return Play(keyboard, {.usage = usage});
}

std::string Release(MachineKeyboard& keyboard, uint32_t usage) {
  return Play(keyboard, {.usage = usage, .down = false});
}

TEST(MachineKeyboardTest, ALetter) {
  MachineKeyboard keyboard;
  EXPECT_EQ(Press(keyboard, kA), "down KeyA a 65, char KeyA a 97 U+97");
  EXPECT_EQ(Release(keyboard, kA), "up KeyA a 65");
}

TEST(MachineKeyboardTest, AKeyThatIsHeldRepeats) {
  MachineKeyboard keyboard;
  Press(keyboard, kA);
  EXPECT_EQ(Press(keyboard, kA), "down KeyA a 65 repeat, char KeyA a 97 U+97");
  EXPECT_EQ(Play(keyboard, {.usage = kA, .never_repeats = true}),
            "down KeyA a 65, char KeyA a 97 U+97");
}

TEST(MachineKeyboardTest, Shift) {
  MachineKeyboard keyboard;
  // An event may say Shift with no Shift key down, and only that one does.
  EXPECT_EQ(Play(keyboard, {.usage = kA, .says_shift = true}),
            "down KeyA A 65 shift, char KeyA A 65 U+65 shift");
  EXPECT_EQ(Release(keyboard, kA), "up KeyA a 65");

  EXPECT_EQ(Press(keyboard, kShiftLeft), "down ShiftLeft Shift 16 shift left");
  EXPECT_EQ(Press(keyboard, k1),
            "down Digit1 ! 49 shift, char Digit1 ! 33 U+33 shift");
  EXPECT_EQ(Release(keyboard, kShiftLeft), "up ShiftLeft Shift 16 left");
  EXPECT_EQ(Release(keyboard, k1), "up Digit1 1 49");
}

TEST(MachineKeyboardTest, ALockTurnsOnceForEachPress) {
  MachineKeyboard keyboard;
  EXPECT_EQ(Press(keyboard, kCapsLock), "down CapsLock CapsLock 20 caps");
  EXPECT_EQ(Press(keyboard, kCapsLock),
            "down CapsLock CapsLock 20 caps repeat");
  EXPECT_EQ(Release(keyboard, kCapsLock), "up CapsLock CapsLock 20 caps");
  EXPECT_EQ(Press(keyboard, kA),
            "down KeyA A 65 caps, char KeyA A 65 U+65 caps");
  Press(keyboard, kCapsLock);
  EXPECT_EQ(Release(keyboard, kA), "up KeyA a 65");
}

TEST(MachineKeyboardTest, TheNumericPadWithNumLock) {
  MachineKeyboard keyboard;
  EXPECT_EQ(Press(keyboard, kNumpad1), "down Numpad1 End 35 pad");
  EXPECT_EQ(Release(keyboard, kNumpad1), "up Numpad1 End 35 pad");
  Press(keyboard, kNumLock);
  EXPECT_EQ(Press(keyboard, kNumpad1),
            "down Numpad1 1 97 num pad, char Numpad1 1 49 U+49 num pad");
  Release(keyboard, kNumpad1);
  // Shift makes it a key of navigation again, whose event doesn't say Shift.
  Press(keyboard, kShiftLeft);
  EXPECT_EQ(Press(keyboard, kNumpad1), "down Numpad1 End 35 num pad");
}

TEST(MachineKeyboardTest, AKeyOfTheNumericPadThatIsACharacter) {
  // WebDriver's keys of the pad are their digits whatever Num Lock says.
  MachineKeyboard keyboard;
  EXPECT_EQ(Play(keyboard, {.usage = kNumpad1, .character = U'1'}),
            "down Numpad1 1 97 pad, char Numpad1 1 49 U+49 pad");
  EXPECT_EQ(
      Play(keyboard, {.usage = kNumpad1, .down = false, .character = U'1'}),
      "up Numpad1 1 97 pad");
}

TEST(MachineKeyboardTest, ControlAndAlt) {
  MachineKeyboard keyboard;
  Press(keyboard, kControlLeft);
  EXPECT_EQ(Press(keyboard, kA).substr(0, 25), "down KeyA a 65 control, c");
  EXPECT_EQ(keyboard.Play({.usage = kA}).back().text, u"\x01");
  Release(keyboard, kA);
  Release(keyboard, kControlLeft);

  Press(keyboard, kAltLeft);
  EXPECT_EQ(Press(keyboard, kA),
            "down KeyA a 65 alt system, char KeyA a 97 U+97 alt system");
}

TEST(MachineKeyboardTest, TheReturnCharacterNeedsTheEnterKey) {
  MachineKeyboard keyboard;
  // The key came up in another window than it went down in.
  EXPECT_EQ(Release(keyboard, kEnter), "");
  EXPECT_EQ(keyboard.Play({.usage = kEnter}).size(), 2u);
  EXPECT_EQ(keyboard.Play({.usage = kEnter}).back().text, u"\r");
  EXPECT_EQ(Release(keyboard, kEnter), "up Enter Enter 13");
  // Control and M make the same character.
  Press(keyboard, kControlLeft);
  EXPECT_EQ(keyboard.Play({.usage = kM}).size(), 1u);
}

TEST(MachineKeyboardTest, ACharacterThatNoKeyTypes) {
  MachineKeyboard keyboard;
  EXPECT_EQ(Play(keyboard, {.character = 0xE9}),
            "down  \xC3\xA9 0, char  \xC3\xA9 233 U+233");
  EXPECT_EQ(Play(keyboard, {.down = false, .character = 0xE9}),
            "up  \xC3\xA9 0");
  EXPECT_EQ(keyboard.Play({.character = 0x1F600}).back().text, u"\U0001F600");
}

// The samples of an input.
class Samples {
 public:
  Samples& Pause(uint32_t wait) {
    writer_.Byte(1);
    writer_.U32(wait);
    return *this;
  }
  Samples& Key(uint8_t kind,
               uint32_t usage,
               uint8_t flags = 0,
               uint32_t character = 0) {
    writer_.Byte(kind);
    writer_.U32(0);
    writer_.U32(usage);
    writer_.Byte(flags);
    writer_.U32(character);
    return *this;
  }
  Samples& Text(uint8_t kind, std::string_view text) {
    writer_.Byte(kind);
    writer_.U32(0);
    writer_.Sized(text);
    return *this;
  }
  Samples& Move(int32_t x, int32_t y) {
    writer_.Byte(16);
    writer_.U32(0);
    writer_.U32(static_cast<uint32_t>(x));
    writer_.U32(static_cast<uint32_t>(y));
    return *this;
  }
  Samples& Button(uint8_t kind, uint8_t button) {
    writer_.Byte(kind);
    writer_.U32(0);
    writer_.Byte(button);
    return *this;
  }
  Samples& MoveToElement(int32_t x, int32_t y, std::string_view selector) {
    writer_.Byte(20);
    writer_.U32(0);
    writer_.U32(static_cast<uint32_t>(x));
    writer_.U32(static_cast<uint32_t>(y));
    writer_.Sized(selector);
    return *this;
  }
  std::string Take() { return writer_.Take(); }

 private:
  MessageWriter writer_;
};

TEST(InputMessagesTest, SamplesThatAPagePlays) {
  const std::string samples = Samples()
                                  .Pause(5)
                                  .Text(5, "#field")
                                  .Text(4, "")
                                  .Key(2, kA, kKeySaysShift)
                                  .Key(3, kA)
                                  .Key(2, 0, kKeyNeverRepeats, 0x1F600)
                                  .Move(kMinMousePlace, kMaxMousePlace)
                                  .Button(17, 0)
                                  .Button(18, kMaxMouseButton)
                                  .MoveToElement(-3, 4, "#button")
                                  .Take();
  EXPECT_FALSE(InputSamplesRefusal(samples));

  InputSampleReader reader(samples);
  EXPECT_EQ(reader.Next()->wait, 5u);
  EXPECT_EQ(reader.Next()->text, "#field");
  EXPECT_TRUE(reader.Next()->kind == InputSampleKind::kClipboard);
  EXPECT_EQ(reader.Next()->flags, kKeySaysShift);
  EXPECT_TRUE(reader.Next()->kind == InputSampleKind::kKeyUp);
  EXPECT_EQ(reader.Next()->character, 0x1F600u);
  const InputSample move = *reader.Next();
  EXPECT_EQ(move.x, kMinMousePlace);
  EXPECT_EQ(move.y, kMaxMousePlace);
  EXPECT_TRUE(reader.Next()->kind == InputSampleKind::kMouseDown);
  EXPECT_EQ(reader.Next()->button, kMaxMouseButton);
  const InputSample to_element = *reader.Next();
  EXPECT_EQ(to_element.x, -3);
  EXPECT_EQ(to_element.y, 4);
  EXPECT_EQ(to_element.text, "#button");
  EXPECT_TRUE(reader.done());
}

TEST(InputMessagesTest, SamplesThatAPageRefuses) {
  const auto refusal = [](Samples samples) {
    return InputSamplesRefusal(samples.Take()).value_or("none");
  };
  EXPECT_EQ(refusal(Samples()), "an input with no samples");
  EXPECT_EQ(refusal(Samples().Key(6, kA)), "an input of the unknown kind 6");
  EXPECT_EQ(refusal(Samples().Key(2, 0x070000)),
            "an input of the unknown key 458752");
  EXPECT_EQ(refusal(Samples().Key(2, kA, 4)),
            "an input of a key whose flags are 4");
  EXPECT_EQ(refusal(Samples().Key(2, 0)),
            "an input of neither a key nor a character");
  EXPECT_EQ(refusal(Samples().Key(2, kA, 0, 0xD800)),
            "an input of a key whose character is 55296");
  EXPECT_EQ(refusal(Samples().Key(2, kA, 0, 0x110000)),
            "an input of a key whose character is 1114112");
  EXPECT_EQ(refusal(Samples().Text(4, "\xFF")),
            "an input of a clipboard that is not UTF-8");
  EXPECT_EQ(refusal(Samples().Text(5, "")),
            "an input whose selector has 0 bytes");
  EXPECT_EQ(refusal(Samples().Text(5, std::string(65537, 'a'))),
            "an input whose selector has 65537 bytes");
  EXPECT_EQ(refusal(Samples().Text(5, "\xFF")),
            "an input of a selector that is not UTF-8");
  EXPECT_EQ(refusal(Samples().Move(kMinMousePlace - 1, 0)),
            "an input that moves the mouse to -32769,0");
  EXPECT_EQ(refusal(Samples().Move(0, kMaxMousePlace + 1)),
            "an input that moves the mouse to 0,32768");
  EXPECT_EQ(refusal(Samples().Button(17, kMaxMouseButton + 1)),
            "an input of the mouse's unknown button 5");
  EXPECT_EQ(refusal(Samples().MoveToElement(kMaxMousePlace + 1, 0, "a")),
            "an input that moves the mouse to 32768,0");
  EXPECT_EQ(refusal(Samples().MoveToElement(0, 0, "")),
            "an input whose selector has 0 bytes");
  std::string cut_short = Samples().Move(0, 0).Take();
  cut_short.pop_back();
  EXPECT_EQ(InputSamplesRefusal(cut_short).value_or("none"),
            "an input sample cut short");
  cut_short = Samples().Key(2, kA).Take();
  cut_short.pop_back();
  EXPECT_EQ(InputSamplesRefusal(cut_short).value_or("none"),
            "an input sample cut short");
}

TEST(InputMessagesTest, TheLimitsOfAnInput) {
  Samples most;
  for (size_t i = 0; i < kMaxInputSamples; ++i) {
    most.Pause(0);
  }
  std::string samples = most.Take();
  EXPECT_FALSE(InputSamplesRefusal(samples));
  samples += Samples().Pause(0).Take();
  EXPECT_EQ(InputSamplesRefusal(samples).value_or("none"),
            "an input of more than 65536 samples");

  constexpr uint32_t kHalfAnHour = kMaxInputDuration / 2;
  EXPECT_FALSE(InputSamplesRefusal(
      Samples().Pause(kHalfAnHour).Pause(kHalfAnHour).Take()));
  EXPECT_EQ(InputSamplesRefusal(
                Samples().Pause(kHalfAnHour).Pause(kHalfAnHour + 1).Take())
                .value_or("none"),
            "an input that takes more than an hour");
}

TEST(InputMessagesTest, TheSamplesThatActivate) {
  // Moves, waits, what comes up and what sets nothing off.
  EXPECT_EQ(CountActivatingSamples(Samples()
                                       .Pause(5)
                                       .Move(10, 10)
                                       .MoveToElement(0, 0, "#t")
                                       .Text(4, "text")
                                       .Text(5, "#t")
                                       .Button(18, 0)
                                       .Key(3, 0x070004)
                                       .Take()),
            0u);
  // Each button that goes down.
  EXPECT_EQ(CountActivatingSamples(
                Samples().Move(10, 10).Button(17, 0).Button(18, 0).Take()),
            1u);
  EXPECT_EQ(
      CountActivatingSamples(Samples().Button(17, 1).Button(17, 2).Take()), 2u);
  // Shift, Control, Caps Lock and Escape, by its key and by its character.
  EXPECT_EQ(CountActivatingSamples(Samples()
                                       .Key(2, 0x0700E1)
                                       .Key(2, 0x0700E0)
                                       .Key(2, 0x070039)
                                       .Key(2, 0x070029)
                                       .Key(2, 0, 0, 0x1B)
                                       .Take()),
            0u);
  // A letter and its repeat, Enter, F1 and a character that no key types.
  EXPECT_EQ(CountActivatingSamples(Samples()
                                       .Key(2, 0x070004)
                                       .Key(2, 0x070004)
                                       .Key(2, 0x070028)
                                       .Key(2, 0x07003A)
                                       .Key(2, 0, 0, 0xE9)
                                       .Take()),
            5u);
}

base::TimeDelta g_later;

TEST(UserActivationStateTest, LastsFiveSecondsOrUntilItIsConsumed) {
  g_later = base::TimeDelta();
  const base::subtle::ScopedTimeClockOverrides clock(
      nullptr,
      [] { return base::subtle::TimeTicksNowIgnoringOverride() + g_later; },
      nullptr);
  UserActivationState state;
  EXPECT_FALSE(state.HasBeenActive());
  EXPECT_FALSE(state.IsActive());
  EXPECT_FALSE(state.ConsumeIfActive());

  state.Activate();
  EXPECT_TRUE(state.HasBeenActive());
  EXPECT_TRUE(state.IsActive());
  EXPECT_TRUE(state.ConsumeIfActive());
  EXPECT_FALSE(state.IsActive());
  EXPECT_TRUE(state.HasBeenActive());

  state.Activate();
  g_later = base::Seconds(4);
  EXPECT_TRUE(state.IsActive());
  g_later = base::Seconds(6);
  EXPECT_FALSE(state.IsActive());
  EXPECT_FALSE(state.ConsumeIfActive());
  EXPECT_TRUE(state.HasBeenActive());

  state.Clear();
  EXPECT_FALSE(state.HasBeenActive());
}

}  // namespace

}  // namespace mitto
