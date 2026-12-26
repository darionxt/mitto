// The messages of a caller's input: a Session asks its Page to play the keys
// that a caller presses, each at its time, and the Page answers once its page
// has seen the last of them. Two types carry them, kInput to the Page and
// kInputPlayed to the Session. The library checks the samples of a caller by
// the same rules that the Page reads them by, so that a wrong one never ends a
// Page, and reads what a Page sends as hostile input.
//
// docs/runtime.md describes each message.

#ifndef MITTO_INPUT_MESSAGES_H_
#define MITTO_INPUT_MESSAGES_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/types/expected.h"

namespace mitto {

// How many samples one message may hold, and how long all of their waits may
// be together, in microseconds: an hour.
inline constexpr size_t kMaxInputSamples = 65536;
inline constexpr uint64_t kMaxInputDuration = 3'600'000'000;

// The longest selector of a kFocus, a kMouseMoveToElement or a kLocate, in
// bytes.
inline constexpr size_t kMaxInputSelectorSize = 65536;

// What a sample does.
enum class InputSampleKind : uint8_t {
  // Nothing but wait.
  kPause = 1,
  kKeyDown = 2,
  kKeyUp = 3,
  // Sets the text of the Page's clipboard, which fires nothing.
  kClipboard = 4,
  // Goes on once an element has the focus or holds it.
  kFocus = 5,
  // The mouse moves to a place.
  kMouseMove = 16,
  // A button of the mouse goes down or comes up where the mouse is.
  kMouseDown = 17,
  kMouseUp = 18,
  // The mouse's wheel turns where the mouse is.
  kMouseWheel = 19,
  // The mouse moves to a place in the first element that a selector matches,
  // where that is at the sample's time.
  kMouseMoveToElement = 20,
};

// How far from the top left of the viewport a kMouseMove may go, or from the
// middle of its element a kMouseMoveToElement, which is what a message of
// Windows holds.
inline constexpr int32_t kMinMousePlace = -32768;
inline constexpr int32_t kMaxMousePlace = 32767;

// How far a kMouseWheel may turn, which is a thousand notches, and its flag for
// CSS pixels, as WebDriver has them, whose scroll is not smooth.
inline constexpr int32_t kMaxMouseWheelDelta = 120'000;
inline constexpr uint8_t kMouseWheelInCssPixels = 1;

// The largest MouseEvent.button of a kMouseDown or a kMouseUp.
inline constexpr uint8_t kMaxMouseButton = 4;

// The flags of a key's sample.
// The event says Shift although no Shift key is down.
inline constexpr uint8_t kKeySaysShift = 1;
// The event is no repeat, although the key is down.
inline constexpr uint8_t kKeyNeverRepeats = 2;

struct InputSample {
  InputSampleKind kind = InputSampleKind::kPause;
  // The microseconds since the sample before.
  uint32_t wait = 0;
  // kKeyDown and kKeyUp: the key as FindUsKey() takes it, or 0 for a character
  // that no US key types, the flags above, and the character, or 0 for the
  // key's own.
  uint32_t key = 0;
  uint8_t flags = 0;
  uint32_t character = 0;
  // kMouseWheel: how far it turns to the right and down, in the 120th parts of
  // a notch that Windows counts, or in CSS pixels as `flags` say.
  // kMouseMove: the place, from the top left of the window's viewport, in
  // pixels of the display. Outside the viewport the mouse leaves the page.
  // kMouseMoveToElement: the place from the middle of the part of the element
  // that is in the viewport, in CSS pixels.
  int32_t x = 0;
  int32_t y = 0;
  // kMouseDown and kMouseUp: the button as MouseEvent.button has it.
  uint8_t button = 0;
  // kClipboard's text or a selector, in the bytes that the reader reads.
  std::string_view text;
};

// Walks the samples of a message, so that they stay the bytes that they came as
// until each is played.
class InputSampleReader {
 public:
  explicit InputSampleReader(std::string_view samples) : rest_(samples) {}

  // The next sample, or why the bytes hold none.
  base::expected<InputSample, std::string> Next();
  bool done() const { return rest_.empty(); }

 private:
  std::string_view rest_;
};

// Why a Page refuses the samples, or nothing if it plays them.
std::optional<std::string> InputSamplesRefusal(std::string_view samples);

struct PageInput {
  // The number of the call, from the same counter as kEvaluate's.
  uint64_t call = 0;
  // The window that gets the input, as kEvaluate names it.
  uint64_t window = 0;
  // Whether the first sample's wait counts from the last sample of the call
  // before, and not from the message's arrival.
  bool after = false;
  // The samples, which an InputSampleReader walks.
  std::string samples;
};

// How an input or a kLocate went.
enum class PageInputOutcome : uint8_t {
  kPlayed = 0,
  // No element matches a selector.
  kNoElement = 1,
  // The selector doesn't parse.
  kBadSelector = 2,
  // The element doesn't have the focus, and only a pointer gives it that.
  kNeedsPointer = 3,
  // The window closed before the last sample.
  kWindowClosed = 4,
  // The mouse would press a button or go to an element outside the viewport, or
  // to an element that has no box. Of a kLocate, an element that has no box, or
  // that no turn of the wheel brings into view.
  kOutsideViewport = 5,
  // The button that would go down is down, or the one that would come up is up.
  kButtonState = 6,
  // The mouse is where the element shows, but over another one. Only a kLocate
  // ends so.
  kCovered = 7,
};

struct PageInputPlayed {
  uint64_t call = 0;
  PageInputOutcome outcome = PageInputOutcome::kPlayed;
  // Why it was not all played, and nothing for kPlayed.
  std::string message;
};

// A question for where a person sees an element.
struct PageLocate {
  // The number of the call, from the same counter as kEvaluate's.
  uint64_t call = 0;
  // The window whose document has the element, as kEvaluate names it.
  uint64_t window = 0;
  std::string selector;
};

// Where things are in a window's viewport, from its top left corner, all in the
// pixels of the display.
struct PagePlaces {
  int32_t viewport_width = 0;
  int32_t viewport_height = 0;
  // The mouse, or -1,-1 while it is outside the viewport.
  int32_t mouse_x = -1;
  int32_t mouse_y = -1;
  // What shows of the element, or of the box that has to scroll to show it.
  int32_t area_x = 0;
  int32_t area_y = 0;
  int32_t area_width = 0;
  int32_t area_height = 0;
  // How far that box has to scroll to the right and down.
  int32_t scroll_x = 0;
  int32_t scroll_y = 0;
};

// The longest side of a viewport that a kLocated has, so that a kMouseMove goes
// to any place in it.
inline constexpr int32_t kMaxLocatedViewport = kMaxMousePlace;

struct PageLocated {
  uint64_t call = 0;
  // kPlayed for an element that shows, or that the wheel brings into view.
  PageInputOutcome outcome = PageInputOutcome::kPlayed;
  // With another outcome than kPlayed without an area, and without anything
  // for kWindowClosed.
  PagePlaces places;
  // Why the outcome is not kPlayed, and nothing for kPlayed.
  std::string message;
};

// Why a Page refuses the selector of a kLocate, or nothing if it looks for it.
std::optional<std::string> SelectorRefusal(std::string_view selector);

// `input.samples` are some that InputSamplesRefusal() finds nothing wrong with,
// at most kMaxInputSamplesSize bytes.
std::string EncodeInputPayload(const PageInput& input);
base::expected<PageInput, std::string> ReadInputPayload(std::string payload);

// A message that does not fit in a frame loses its end.
std::string EncodeInputPlayedPayload(const PageInputPlayed& played);
base::expected<PageInputPlayed, std::string> ReadInputPlayedPayload(
    std::string_view payload);

// `locate.selector` is one that SelectorRefusal() finds nothing wrong with.
std::string EncodeLocatePayload(const PageLocate& locate);
base::expected<PageLocate, std::string> ReadLocatePayload(
    std::string_view payload);

// A message that does not fit in a frame loses its end.
std::string EncodeLocatedPayload(const PageLocated& located);
base::expected<PageLocated, std::string> ReadLocatedPayload(
    std::string_view payload);

}  // namespace mitto

#endif  // MITTO_INPUT_MESSAGES_H_
