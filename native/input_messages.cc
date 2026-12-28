#include "mitto/input_messages.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/message_coding.h"
#include "mitto/page_messages.h"

namespace mitto {

namespace {

// The flag of a kInput whose first sample counts from the call before.
constexpr uint8_t kAfterFlag = 1;

base::unexpected<std::string> CutShort() {
  return base::unexpected(std::string("an input sample cut short"));
}

// Reads a selector's size and the selector, or says why it is none.
std::optional<std::string> ReadSelector(MessageReader& reader,
                                        std::string_view& selector) {
  if (!reader.Sized(selector)) {
    return CutShort().error();
  }
  return SelectorRefusal(selector);
}

// Reads where a sample moves the mouse, or says why it can't go there.
std::optional<std::string> ReadMousePlace(MessageReader& reader,
                                          InputSample& sample) {
  uint32_t x = 0;
  uint32_t y = 0;
  if (!reader.U32(x) || !reader.U32(y)) {
    return CutShort().error();
  }
  sample.x = static_cast<int32_t>(x);
  sample.y = static_cast<int32_t>(y);
  if (std::min(sample.x, sample.y) < kMinMousePlace ||
      std::max(sample.x, sample.y) > kMaxMousePlace) {
    return base::StrCat({"an input that moves the mouse to ",
                         base::NumberToString(sample.x), ",",
                         base::NumberToString(sample.y)});
  }
  return std::nullopt;
}

std::optional<std::string> ReadMouseWheel(MessageReader& reader,
                                          InputSample& sample) {
  uint32_t x = 0;
  uint32_t y = 0;
  if (!reader.U32(x) || !reader.U32(y) || !reader.Byte(sample.flags)) {
    return CutShort().error();
  }
  sample.x = static_cast<int32_t>(x);
  sample.y = static_cast<int32_t>(y);
  if (std::min(sample.x, sample.y) < -kMaxMouseWheelDelta ||
      std::max(sample.x, sample.y) > kMaxMouseWheelDelta) {
    return base::StrCat({"an input that turns the mouse's wheel by ",
                         base::NumberToString(sample.x), ",",
                         base::NumberToString(sample.y)});
  }
  if (!sample.x && !sample.y) {
    return "an input that does not turn the mouse's wheel";
  }
  if (sample.flags & ~kMouseWheelInCssPixels) {
    return base::StrCat({"an input of the mouse's wheel whose flags are ",
                         base::NumberToString(sample.flags)});
  }
  return std::nullopt;
}

// The numbers of `places` in the order that a kLocated has them.
template <typename Places>
auto NumbersOf(Places& places) {
  return std::to_array({&places.viewport.x, &places.viewport.y, &places.mouse.x,
                        &places.mouse.y, &places.area.x, &places.area.y,
                        &places.area_size.x, &places.area_size.y,
                        &places.scroll.x, &places.scroll.y});
}

// Whether a mouse can go anywhere in what `places` says.
bool ArePlacesInViewport(const PagePlaces& places) {
  const auto is_within = [](int32_t start, int32_t size, int32_t viewport) {
    return start >= 0 && size >= 0 && start <= viewport &&
           size <= viewport - start;
  };
  const bool has_mouse = is_within(places.mouse.x, 1, places.viewport.x) &&
                         is_within(places.mouse.y, 1, places.viewport.y);
  return places.viewport.x >= 0 && places.viewport.y >= 0 &&
         std::max(places.viewport.x, places.viewport.y) <=
             kMaxLocatedViewport &&
         (has_mouse || (places.mouse.x == -1 && places.mouse.y == -1)) &&
         is_within(places.area.x, places.area_size.x, places.viewport.x) &&
         is_within(places.area.y, places.area_size.y, places.viewport.y);
}

// Whether `outcome` is one of a kLocate.
bool IsOutcomeOfLocate(PageInputOutcome outcome) {
  switch (outcome) {
    case PageInputOutcome::kPlayed:
    case PageInputOutcome::kNoElement:
    case PageInputOutcome::kBadSelector:
    case PageInputOutcome::kWindowClosed:
    case PageInputOutcome::kOutsideViewport:
    case PageInputOutcome::kCovered:
      return true;
    case PageInputOutcome::kNeedsPointer:
    case PageInputOutcome::kButtonState:
      return false;
  }
  return false;
}

// Why `message` can't say why the outcome of `what` is `outcome`, or nothing if
// it can.
std::optional<std::string> MessageRefusal(std::string_view what,
                                          PageInputOutcome outcome,
                                          std::string_view message) {
  if (outcome == PageInputOutcome::kPlayed && !message.empty()) {
    return base::StrCat({what, " that went well and says why not"});
  }
  if (!base::IsStringUTF8AllowingNoncharacters(message)) {
    return base::StrCat({what, " that is not UTF-8"});
  }
  return std::nullopt;
}

}  // namespace

std::optional<std::string> SelectorRefusal(std::string_view selector) {
  if (selector.empty() || selector.size() > kMaxInputSelectorSize) {
    return base::StrCat({"an input whose selector has ",
                         base::NumberToString(selector.size()), " bytes"});
  }
  if (!base::IsStringUTF8AllowingNoncharacters(selector)) {
    return "an input of a selector that is not UTF-8";
  }
  return std::nullopt;
}

base::expected<InputSample, std::string> InputSampleReader::Next() {
  MessageReader reader(rest_);
  uint8_t kind = 0;
  InputSample sample;
  if (!reader.Byte(kind) || !reader.U32(sample.wait)) {
    return CutShort();
  }
  sample.kind = static_cast<InputSampleKind>(kind);
  switch (sample.kind) {
    case InputSampleKind::kPause:
      break;
    case InputSampleKind::kKeyDown:
    case InputSampleKind::kKeyUp:
      if (!reader.U32(sample.key) || !reader.Byte(sample.flags) ||
          !reader.U32(sample.character)) {
        return CutShort();
      }
      if (sample.key && !FindUsKey(sample.key)) {
        return base::unexpected(
            base::StrCat({"an input of the unknown key ",
                          base::NumberToString(sample.key)}));
      }
      if (sample.flags & ~(kKeySaysShift | kKeyNeverRepeats)) {
        return base::unexpected(
            base::StrCat({"an input of a key whose flags are ",
                          base::NumberToString(sample.flags)}));
      }
      if (sample.character &&
          !base::IsValidCodepoint(static_cast<int32_t>(sample.character))) {
        return base::unexpected(
            base::StrCat({"an input of a key whose character is ",
                          base::NumberToString(sample.character)}));
      }
      if (!sample.key && !sample.character) {
        return base::unexpected("an input of neither a key nor a character");
      }
      break;
    case InputSampleKind::kClipboard:
      if (!reader.Sized(sample.text)) {
        return CutShort();
      }
      if (!base::IsStringUTF8AllowingNoncharacters(sample.text)) {
        return base::unexpected("an input of a clipboard that is not UTF-8");
      }
      break;
    case InputSampleKind::kFocus:
      if (std::optional<std::string> refusal =
              ReadSelector(reader, sample.text)) {
        return base::unexpected(*std::move(refusal));
      }
      break;
    case InputSampleKind::kMouseMove:
      if (std::optional<std::string> refusal = ReadMousePlace(reader, sample)) {
        return base::unexpected(*std::move(refusal));
      }
      break;
    case InputSampleKind::kMouseDown:
    case InputSampleKind::kMouseUp:
      if (!reader.Byte(sample.button)) {
        return CutShort();
      }
      if (sample.button > kMaxMouseButton) {
        return base::unexpected(
            base::StrCat({"an input of the mouse's unknown button ",
                          base::NumberToString(sample.button)}));
      }
      break;
    case InputSampleKind::kMouseWheel:
      if (std::optional<std::string> refusal = ReadMouseWheel(reader, sample)) {
        return base::unexpected(*std::move(refusal));
      }
      break;
    default:
      return base::unexpected(base::StrCat(
          {"an input of the unknown kind ", base::NumberToString(kind)}));
  }
  rest_ = reader.Rest();
  return sample;
}

std::optional<std::string> InputSamplesRefusal(std::string_view samples) {
  if (samples.empty()) {
    return "an input with no samples";
  }
  size_t count = 0;
  uint64_t duration = 0;
  InputSampleReader reader(samples);
  while (!reader.done()) {
    base::expected<InputSample, std::string> sample = reader.Next();
    if (!sample.has_value()) {
      return std::move(sample).error();
    }
    duration += sample->wait;
    if (++count > kMaxInputSamples) {
      return base::StrCat({"an input of more than ",
                           base::NumberToString(kMaxInputSamples), " samples"});
    }
    if (duration > kMaxInputDuration) {
      return "an input that takes more than an hour";
    }
  }
  return std::nullopt;
}

size_t CountActivatingSamples(std::string_view samples) {
  size_t count = 0;
  InputSampleReader reader(samples);
  while (!reader.done()) {
    const base::expected<InputSample, std::string> sample = reader.Next();
    CHECK(sample.has_value());
    if (sample->kind == InputSampleKind::kMouseDown) {
      ++count;
    } else if (sample->kind == InputSampleKind::kKeyDown) {
      // KeyboardEventManager::KeyEvent()'s rule, with the names that
      // MachineKeyboard gives. A key without one types a character.
      const std::u16string name =
          sample->character
              ? CharacterKeyName(static_cast<char32_t>(sample->character))
              : std::u16string(FindUsKey(sample->key)->name);
      if (!IsModifierKeyName(name) && name != u"Escape") {
        ++count;
      }
    }
  }
  return count;
}

std::string EncodeInputPayload(const PageInput& input) {
  CHECK_LE(input.samples.size(), kMaxInputSamplesSize);
  DCHECK(!InputSamplesRefusal(input.samples));
  MessageWriter writer;
  writer.U64(input.call);
  writer.U64(input.window);
  writer.Byte(input.after ? kAfterFlag : 0);
  writer.Raw(input.samples);
  return writer.Take();
}

base::expected<PageInput, std::string> ReadInputPayload(std::string payload) {
  MessageReader reader(payload);
  PageInput input;
  uint8_t flags = 0;
  if (!reader.U64(input.call) || !reader.U64(input.window) ||
      !reader.Byte(flags)) {
    return base::unexpected(base::StrCat(
        {"an input of ", base::NumberToString(payload.size()), " bytes"}));
  }
  if (flags & ~kAfterFlag) {
    return base::unexpected(base::StrCat(
        {"an input whose flags are ", base::NumberToString(flags)}));
  }
  input.after = flags & kAfterFlag;
  const std::string_view samples = reader.Rest();
  if (std::optional<std::string> refusal = InputSamplesRefusal(samples)) {
    return base::unexpected(*std::move(refusal));
  }
  payload.erase(0, payload.size() - samples.size());
  input.samples = std::move(payload);
  return input;
}

std::string EncodeInputPlayedPayload(const PageInputPlayed& played) {
  CHECK(played.outcome != PageInputOutcome::kPlayed || played.message.empty());
  MessageWriter writer;
  writer.U64(played.call);
  writer.Byte(static_cast<uint8_t>(played.outcome));
  writer.Raw(
      base::TruncateUTF8ToByteSize(played.message, kMaxInputPlayedMessageSize));
  return writer.Take();
}

base::expected<PageInputPlayed, std::string> ReadInputPlayedPayload(
    std::string_view payload) {
  MessageReader reader(payload);
  PageInputPlayed played;
  uint8_t outcome = 0;
  if (!reader.U64(played.call) || !reader.Byte(outcome)) {
    return base::unexpected(
        base::StrCat({"an input's end of ",
                      base::NumberToString(payload.size()), " bytes"}));
  }
  // None of an input is kCovered.
  if (outcome > static_cast<uint8_t>(PageInputOutcome::kButtonState)) {
    return base::unexpected(base::StrCat(
        {"an input's end whose outcome is ", base::NumberToString(outcome)}));
  }
  played.outcome = static_cast<PageInputOutcome>(outcome);
  const std::string_view message = reader.Rest();
  if (std::optional<std::string> refusal =
          MessageRefusal("an input's end", played.outcome, message)) {
    return base::unexpected(*std::move(refusal));
  }
  played.message = std::string(message);
  return played;
}

std::string EncodeLocatePayload(const PageLocate& locate) {
  DCHECK(!SelectorRefusal(locate.selector));
  MessageWriter writer;
  writer.U64(locate.call);
  writer.U64(locate.window);
  writer.Raw(locate.selector);
  return writer.Take();
}

base::expected<PageLocate, std::string> ReadLocatePayload(
    std::string_view payload) {
  MessageReader reader(payload);
  PageLocate locate;
  if (!reader.U64(locate.call) || !reader.U64(locate.window)) {
    return base::unexpected(
        base::StrCat({"a question for an element of ",
                      base::NumberToString(payload.size()), " bytes"}));
  }
  const std::string_view selector = reader.Rest();
  if (std::optional<std::string> refusal = SelectorRefusal(selector)) {
    return base::unexpected(*std::move(refusal));
  }
  locate.selector = std::string(selector);
  return locate;
}

std::string EncodeLocatedPayload(const PageLocated& located) {
  CHECK(IsOutcomeOfLocate(located.outcome));
  CHECK(located.outcome != PageInputOutcome::kPlayed ||
        located.message.empty());
  DCHECK(ArePlacesInViewport(located.places));
  MessageWriter writer;
  writer.U64(located.call);
  writer.Byte(static_cast<uint8_t>(located.outcome));
  for (const int32_t* const number : NumbersOf(located.places)) {
    writer.U32(static_cast<uint32_t>(*number));
  }
  writer.Raw(
      base::TruncateUTF8ToByteSize(located.message, kMaxLocatedMessageSize));
  return writer.Take();
}

base::expected<PageLocated, std::string> ReadLocatedPayload(
    std::string_view payload) {
  MessageReader reader(payload);
  PageLocated located;
  uint8_t outcome = 0;
  bool is_whole = reader.U64(located.call) && reader.Byte(outcome);
  for (int32_t* const number : NumbersOf(located.places)) {
    uint32_t value = 0;
    is_whole = is_whole && reader.U32(value);
    *number = static_cast<int32_t>(value);
  }
  if (!is_whole) {
    return base::unexpected(
        base::StrCat({"an element's place of ",
                      base::NumberToString(payload.size()), " bytes"}));
  }
  located.outcome = static_cast<PageInputOutcome>(outcome);
  if (!IsOutcomeOfLocate(located.outcome)) {
    return base::unexpected(
        base::StrCat({"an element's place whose outcome is ",
                      base::NumberToString(outcome)}));
  }
  const PagePlaces& places = located.places;
  if (!ArePlacesInViewport(places)) {
    return base::unexpected("an element's place outside the viewport");
  }
  const bool has_area = places.area_size.x > 0 && places.area_size.y > 0;
  const bool is_empty = !places.area.x && !places.area.y &&
                        !places.area_size.x && !places.area_size.y;
  const bool shows = located.outcome == PageInputOutcome::kPlayed ||
                     located.outcome == PageInputOutcome::kCovered;
  const bool scrolls = places.scroll.x || places.scroll.y;
  if ((shows ? !has_area : !is_empty) ||
      (scrolls && located.outcome != PageInputOutcome::kPlayed)) {
    return base::unexpected(
        "an element's place whose area does not match its outcome");
  }
  const std::string_view message = reader.Rest();
  if (std::optional<std::string> refusal =
          MessageRefusal("an element's place", located.outcome, message)) {
    return base::unexpected(*std::move(refusal));
  }
  located.message = std::string(message);
  return located;
}

}  // namespace mitto
