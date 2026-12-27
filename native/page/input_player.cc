#include "mitto/page/input_player.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/types/expected.h"
#include "mitto/dom/pending_user_input.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/vector2d.h"

namespace mitto {
namespace {

// How late a timer may be before the samples behind it shift too. One that is
// later, as when the computer slept, moves them all, so that none is played in
// a burst to catch up.
constexpr base::TimeDelta kTimerSlack = base::Milliseconds(20);

// A wait longer than this ends with a precise timer and begins with another,
// which leaves Windows' timer as it is for most of it.
constexpr base::TimeDelta kLongWait = base::Milliseconds(200);

// What navigator.scheduling.isInputPending() may tell of `event`: nothing of
// the mouse that leaves the window, as no frame is where it goes.
PendingUserInput::Event PendingMouseEvent(const WebMouseEvent& event) {
  if (event.type == WebMouseEvent::Type::kMouseLeave) {
    return {};
  }
  return {.attribution = PendingUserInput::Attribution::kTargetedFrame,
          .is_continuous = event.type == WebMouseEvent::Type::kMouseMove,
          .position = event.position_in_widget};
}

}  // namespace

InputStep::InputStep() = default;
InputStep::InputStep(InputStep&&) = default;
InputStep& InputStep::operator=(InputStep&&) = default;
InputStep::~InputStep() = default;

struct InputPlayer::Playing {
  explicit Playing(PageInput from)
      : input(std::move(from)), reader(input.samples) {}

  const PageInput input;
  // Reads `input`'s samples, each as its turn comes.
  InputSampleReader reader;
  // The sample whose wait hasn't passed.
  std::optional<InputSample> next;
  // The keys that it has pressed and not let go.
  std::set<uint32_t> down;
  std::set<uint8_t> buttons_down;
  // The sample that the main thread is asked about.
  std::optional<InputSampleKind> needs_answer;
  const PreciseTimers precise_timers;
};

InputPlayer::InputPlayer(base::RepeatingCallback<void(InputStep)> post)
    : post_(std::move(post)),
      timer_(base::SequencedTaskRunner::GetCurrentDefault()) {}

InputPlayer::~InputPlayer() = default;

void InputPlayer::Start(const MachineMouse::Display& display) {
  mouse_.SetDisplay(display);
  started_ = true;
  for (PageLocate& locate : std::exchange(waiting_locates_, {})) {
    Locate(std::move(locate));
  }
  Run();
}

void InputPlayer::Play(PageInput input) {
  if (closed_windows_.contains(input.window)) {
    PostEnd(input);
    return;
  }
  if (!playing_ && (!input.after || last_.is_null())) {
    last_ = base::TimeTicks::Now();
  }
  // A call that comes while another plays starts after its last sample, as if
  // it came then.
  waiting_.push_back(std::move(input));
  if (started_ && !playing_) {
    Run();
  }
}

void InputPlayer::Locate(PageLocate locate) {
  if (!started_) {
    waiting_locates_.push_back(std::move(locate));
    return;
  }
  InputStep step;
  step.call = locate.call;
  step.window = locate.window;
  step.what = InputStep::Locate{.selector = std::move(locate.selector),
                                .viewport = mouse_.ViewportInPixels(),
                                .mouse = mouse_.PlaceIn(locate.window),
                                .deadline = base::TimeTicks()};
  post_.Run(std::move(step));
}

void InputPlayer::Continue(uint64_t call) {
  if (!playing_ || playing_->input.call != call ||
      playing_->needs_answer != InputSampleKind::kFocus) {
    return;
  }
  playing_->needs_answer.reset();
  last_ = base::TimeTicks::Now();
  Run();
}

void InputPlayer::GoTo(uint64_t call, const gfx::Point& place) {
  if (!playing_ || playing_->input.call != call ||
      playing_->needs_answer != InputSampleKind::kMouseMoveToElement) {
    return;
  }
  playing_->needs_answer.reset();
  last_ = base::TimeTicks::Now();
  PlayMouseMove(gfx::ScaleToRoundedPoint(
      place, static_cast<float>(mouse_.display().scale)));
  Run();
}

void InputPlayer::Stop(uint64_t call) {
  if (!playing_ || playing_->input.call != call) {
    return;
  }
  Skip();
  Run();
}

void InputPlayer::OnWindowClosed(uint64_t window) {
  closed_windows_.insert(window);
  mouse_.OnWindowClosed(window);
  // Those that wait for a call to another window end too.
  std::erase_if(waiting_, [&](const PageInput& input) {
    if (input.window != window) {
      return false;
    }
    PostEnd(input);
    return true;
  });
  if (playing_ && playing_->input.window == window) {
    Skip();
    Run();
  }
}

void InputPlayer::Run() {
  while (true) {
    if (!playing_) {
      if (waiting_.empty()) {
        return;
      }
      playing_ = std::make_unique<Playing>(std::move(waiting_.front()));
      waiting_.pop_front();
    }
    if (!playing_->next) {
      if (playing_->reader.done()) {
        End();
        continue;
      }
      base::expected<InputSample, std::string> sample = playing_->reader.Next();
      CHECK(sample.has_value());
      playing_->next = *std::move(sample);
    }
    const base::TimeTicks due =
        last_ + base::Microseconds(playing_->next->wait);
    const base::TimeTicks now = base::TimeTicks::Now();
    if (due > now) {
      base::OnceClosure run =
          base::BindOnce(&InputPlayer::Run, base::Unretained(this));
      if (due - now > kLongWait) {
        long_wait_timer_.Start(FROM_HERE, due - kLongWait / 2, std::move(run),
                               base::subtle::DelayPolicy::kFlexiblePreferEarly);
      } else {
        timer_.Start(FROM_HERE, due, std::move(run));
      }
      return;
    }
    last_ = std::max(due, now - kTimerSlack);
    const InputSample sample = *std::exchange(playing_->next, std::nullopt);
    if (!PlaySample(sample)) {
      return;
    }
  }
}

bool InputPlayer::PlaySample(const InputSample& sample) {
  switch (sample.kind) {
    case InputSampleKind::kPause:
      Post(InputStep::Pause());
      return true;
    case InputSampleKind::kKeyDown:
    case InputSampleKind::kKeyUp:
      if (sample.kind == InputSampleKind::kKeyDown) {
        playing_->down.insert(sample.key);
      } else {
        playing_->down.erase(sample.key);
      }
      for (WebKeyboardEvent& event : PlayKey(sample)) {
        PendingUserInput::OnEnqueue(
            playing_->input.window,
            {.attribution = PendingUserInput::Attribution::kFocusedFrame});
        Post(std::move(event));
      }
      return true;
    case InputSampleKind::kClipboard:
      Post(InputStep::SetClipboard{std::string(sample.text)});
      return true;
    case InputSampleKind::kFocus:
      playing_->needs_answer = sample.kind;
      Post(InputStep::NeedFocus{std::string(sample.text)});
      return false;
    case InputSampleKind::kMouseMove:
      PlayMouseMove(gfx::Point(sample.x, sample.y));
      return true;
    case InputSampleKind::kMouseDown:
    case InputSampleKind::kMouseUp:
      PlayMouseButton(sample);
      return true;
    case InputSampleKind::kMouseWheel:
      PlayMouseWheel(sample);
      return true;
    case InputSampleKind::kMouseMoveToElement:
      playing_->needs_answer = sample.kind;
      Post(InputStep::NeedPlace{std::string(sample.text),
                                gfx::Vector2d(sample.x, sample.y)});
      return false;
  }
}

std::vector<WebKeyboardEvent> InputPlayer::PlayKey(const InputSample& sample) {
  return keyboard_.Play(
      {.usage = sample.key,
       .down = sample.kind == InputSampleKind::kKeyDown,
       .says_shift = (sample.flags & kKeySaysShift) != 0,
       .never_repeats = (sample.flags & kKeyNeverRepeats) != 0,
       .character = static_cast<char32_t>(sample.character)});
}

void InputPlayer::PlayMouseMove(const gfx::Point& place) {
  settle_timer_.Stop();
  const PageInput& input = playing_->input;
  const std::vector<MachineMouse::Report> reports =
      mouse_.Move(input.window, place, keyboard_.Modifiers());
  // A move that Chrome's browser process keeps to itself still finds out
  // whether the window is there.
  if (reports.empty()) {
    Post(InputStep::Pause());
  }
  PostReports(reports, input.call, input.window);
}

void InputPlayer::PlayMouseButton(const InputSample& sample) {
  const PageInput& input = playing_->input;
  const auto button = static_cast<MachineMouse::Button>(sample.button);
  const bool goes_down = sample.kind == InputSampleKind::kMouseDown;
  if (mouse_.IsDown(button) == goes_down) {
    Refuse(PageInputOutcome::kButtonState,
           base::StrCat({"the mouse's button ",
                         base::NumberToString(sample.button), " is already ",
                         goes_down ? "down" : "up"}));
    return;
  }
  // A press there would be one on Chrome's own window or on another program's.
  if (goes_down && mouse_.window() != input.window) {
    Refuse(PageInputOutcome::kOutsideViewport,
           "the mouse is not in the window's viewport");
    return;
  }
  if (goes_down) {
    playing_->buttons_down.insert(sample.button);
  } else {
    playing_->buttons_down.erase(sample.button);
  }
  const uint32_t modifiers = keyboard_.Modifiers();
  const std::vector<MachineMouse::Report> reports =
      goes_down ? mouse_.Press(button, modifiers)
                : mouse_.Release(button, modifiers);
  if (reports.empty()) {
    Post(InputStep::Pause());
  }
  PostReports(reports, input.call, input.window);
  if (mouse_.NeedsSettling()) {
    settle_timer_.Start(
        FROM_HERE, base::TimeTicks::Now() + MachineMouse::kSettleDelay,
        base::BindOnce(&InputPlayer::SettleMouse, base::Unretained(this)),
        base::subtle::DelayPolicy::kPrecise);
  } else {
    settle_timer_.Stop();
  }
}

void InputPlayer::PlayMouseWheel(const InputSample& sample) {
  const PageInput& input = playing_->input;
  if (!mouse_.IsIn(input.window)) {
    Refuse(PageInputOutcome::kOutsideViewport,
           "the mouse is not in the window's viewport");
    return;
  }
  const gfx::Vector2d delta(sample.x, sample.y);
  const uint32_t modifiers = keyboard_.Modifiers();
  const std::vector<WebMouseWheelEvent> events =
      sample.flags & kMouseWheelInCssPixels
          ? std::vector<WebMouseWheelEvent>{mouse_.TurnByPixels(delta,
                                                                modifiers)}
          : mouse_.Turn(delta, modifiers);
  for (const WebMouseWheelEvent& event : events) {
    PendingUserInput::OnEnqueue(
        input.window,
        {.attribution = PendingUserInput::Attribution::kTargetedFrame,
         .is_continuous = true,
         .position = event.position_in_widget});
    Post(InputStep::Wheel{event});
  }
}

void InputPlayer::SettleMouse() {
  PostReports(mouse_.Settle(keyboard_.Modifiers()), /*call=*/0,
              /*window=*/std::nullopt);
}

void InputPlayer::PostReports(const std::vector<MachineMouse::Report>& reports,
                              uint64_t call,
                              std::optional<uint64_t> window) {
  for (const MachineMouse::Report& report : reports) {
    PendingUserInput::OnEnqueue(report.window, PendingMouseEvent(report.event));
    InputStep step;
    step.call = call;
    step.window = report.window;
    step.what = InputStep::Mouse{.event = report.event,
                                 .may_have_closed = report.window != window,
                                 .comes_twice = report.comes_twice};
    post_.Run(std::move(step));
  }
}

void InputPlayer::Post(decltype(InputStep::what) what) {
  InputStep step;
  step.call = playing_->input.call;
  step.window = playing_->input.window;
  step.what = std::move(what);
  post_.Run(std::move(step));
}

void InputPlayer::Refuse(PageInputOutcome outcome, std::string why) {
  Post(InputStep::Refuse{outcome, std::move(why)});
  Skip();
}

void InputPlayer::Skip() {
  timer_.Stop();
  long_wait_timer_.Stop();
  const auto skip = [&](const InputSample& sample) {
    if (sample.kind == InputSampleKind::kKeyUp &&
        playing_->down.erase(sample.key)) {
      PlayKey(sample);
    }
    if (sample.kind == InputSampleKind::kMouseUp &&
        playing_->buttons_down.erase(sample.button)) {
      mouse_.Release(static_cast<MachineMouse::Button>(sample.button),
                     keyboard_.Modifiers());
    }
  };
  if (playing_->next) {
    skip(*playing_->next);
  }
  while (!playing_->reader.done()) {
    const base::expected<InputSample, std::string> sample =
        playing_->reader.Next();
    CHECK(sample.has_value());
    skip(*sample);
  }
  // What comes next waits from now, not from this call's last sample.
  last_ = base::TimeTicks::Now();
  End();
}

void InputPlayer::End() {
  PostEnd(playing_->input);
  playing_.reset();
}

void InputPlayer::PostEnd(const PageInput& input) {
  InputStep step;
  step.call = input.call;
  step.window = input.window;
  step.what = InputStep::End();
  post_.Run(std::move(step));
}

}  // namespace mitto
