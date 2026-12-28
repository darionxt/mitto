// How an InputPlayer ends its calls. What a page sees of the samples is
// tests/test_page_mouse.py's and those beside it.

#include "mitto/page/input_player.h"

#include <stdint.h>

#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/single_thread_task_executor.h"
#include "mitto/dom/machine_mouse.h"
#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/input_messages.h"
#include "mitto/message_coding.h"
#include "mitto/page_messages.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

constexpr uint64_t kWindow = 71;
constexpr uint64_t kPopup = 72;
constexpr uint32_t kA = 0x070004;
constexpr uint32_t kAnHour = 3'600'000'000;

std::string Move(int32_t x, int32_t y, uint32_t wait = 0) {
  MessageWriter writer;
  writer.Byte(static_cast<uint8_t>(InputSampleKind::kMouseMove));
  writer.U32(wait);
  writer.U32(static_cast<uint32_t>(x));
  writer.U32(static_cast<uint32_t>(y));
  return writer.Take();
}

std::string LeftButton(InputSampleKind kind, uint32_t wait = 0) {
  MessageWriter writer;
  writer.Byte(static_cast<uint8_t>(kind));
  writer.U32(wait);
  writer.Byte(0);
  return writer.Take();
}

std::string Press(uint32_t wait = 0) {
  return LeftButton(InputSampleKind::kMouseDown, wait);
}

std::string Release(uint32_t wait = 0) {
  return LeftButton(InputSampleKind::kMouseUp, wait);
}

std::string Key(InputSampleKind kind) {
  MessageWriter writer;
  writer.Byte(static_cast<uint8_t>(kind));
  writer.U32(0);
  writer.U32(kA);
  writer.Byte(0);
  writer.U32(0);
  return writer.Take();
}

std::string Notch() {
  MessageWriter writer;
  writer.Byte(static_cast<uint8_t>(InputSampleKind::kMouseWheel));
  writer.U32(0);
  writer.U32(0);
  writer.U32(120);
  writer.Byte(0);
  return writer.Take();
}

std::string Pause() {
  MessageWriter writer;
  writer.Byte(static_cast<uint8_t>(InputSampleKind::kPause));
  writer.U32(0);
  return writer.Take();
}

std::string_view NameOf(const InputStep& step) {
  if (const auto* const mouse = std::get_if<InputStep::Mouse>(&step.what)) {
    switch (mouse->event.type) {
      case WebMouseEvent::Type::kMouseDown:
        return "down";
      case WebMouseEvent::Type::kMouseUp:
        return "up";
      case WebMouseEvent::Type::kMouseMove:
        return "move";
      case WebMouseEvent::Type::kMouseLeave:
        return "leave";
    }
  }
  if (std::holds_alternative<WebKeyboardEvent>(step.what)) {
    return "key";
  }
  if (std::holds_alternative<InputStep::Wheel>(step.what)) {
    return "wheel";
  }
  if (std::holds_alternative<InputStep::Refuse>(step.what)) {
    return "refuse";
  }
  return std::holds_alternative<InputStep::Pause>(step.what) ? "pause"
                                                             : "another";
}

// A player whose steps the main thread takes at once.
class Player {
 public:
  Player()
      : player_(
            base::BindRepeating(&Player::TakeStep, base::Unretained(this))) {
    PageStart start;
    start.viewport_width = 1000;
    start.viewport_height = 700;
    player_.Start(MachineMouse::Display::Of(start));
  }

  InputPlayer& operator*() { return player_; }
  InputPlayer* operator->() { return &player_; }

  // Plays a call for `window` and returns the steps of all calls that this
  // brings. One that ends its call has the window that the call is for.
  std::string Play(std::string samples, uint64_t window = kWindow) {
    PageInput input;
    input.call = ++calls_;
    input.window = window;
    input.samples = std::move(samples);
    player_.Play(std::move(input));
    return Take();
  }

  std::string Take() { return std::exchange(steps_, std::string()); }

 private:
  void TakeStep(InputStep step) {
    if (std::holds_alternative<InputStep::Mouse>(step.what) ||
        std::holds_alternative<InputStep::Wheel>(step.what) ||
        std::holds_alternative<WebKeyboardEvent>(step.what)) {
      PendingUserInput::OnDequeue(step.window);
    }
    base::StrAppend(
        &steps_, {steps_.empty() ? "" : ", ", base::NumberToString(step.call),
                  " ", NameOf(step)});
    if (step.ends_in) {
      base::StrAppend(&steps_,
                      {" ends in ", base::NumberToString(*step.ends_in)});
    }
  }

  base::SingleThreadTaskExecutor executor_;
  InputPlayer player_;
  uint64_t calls_ = 0;
  std::string steps_;
};

// The page may close the window once it has the last event of a call, and the
// main thread may do so before this thread goes on. So nothing of the call
// comes behind the step of that event.
TEST(InputPlayerTest, ACallEndsWithItsLastEvent) {
  Player player;
  EXPECT_EQ(player.Play(Move(100, 100)), "1 move ends in 71");
  EXPECT_EQ(player.Play(Press()), "2 down ends in 71");
  EXPECT_EQ(player.Play(Release()), "3 up ends in 71");
  EXPECT_EQ(player.Play(Press() + Release()), "4 down, 4 up ends in 71");
  EXPECT_EQ(player.Play(Notch()), "5 wheel ends in 71");
  // The key and its character, then its release.
  EXPECT_EQ(player.Play(Key(InputSampleKind::kKeyDown)),
            "6 key, 6 key ends in 71");
  EXPECT_EQ(player.Play(Key(InputSampleKind::kKeyUp)), "7 key ends in 71");
  EXPECT_EQ(player.Play(Pause()), "8 pause ends in 71");
}

TEST(InputPlayerTest, ACallThatCannotGoOnEndsWithTheRefusal) {
  Player player;
  EXPECT_EQ(player.Play(Move(100, 100)), "1 move ends in 71");
  EXPECT_EQ(player.Play(Release() + Move(200, 100)), "2 refuse ends in 71");
}

TEST(InputPlayerTest, AWindowThatClosesEndsItsCalls) {
  Player player;
  EXPECT_EQ(player.Play(Move(100, 100) + Move(200, 100, kAnHour), kPopup),
            "1 move");
  EXPECT_EQ(player.Play(Move(100, 100)), "");
  EXPECT_EQ(player.Play(Move(300, 100), kPopup), "");
  // Those that wait, then the one that plays, then the next one.
  player->OnWindowClosed(kPopup);
  EXPECT_EQ(player.Take(),
            "3 pause ends in 72, 1 pause ends in 72, 2 move ends in 71");
  EXPECT_EQ(player.Play(Move(100, 100), kPopup), "4 pause ends in 72");
}

}  // namespace
}  // namespace mitto
