#include "mitto/page/input_player.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/types/expected.h"
#include "mitto/dom/pending_user_input.h"

namespace mitto {
namespace {

// How late a timer may be before the samples behind it shift too. One that is
// later, as when the computer slept, moves them all, so that none is played in
// a burst to catch up.
constexpr base::TimeDelta kTimerSlack = base::Milliseconds(20);

// A wait longer than this ends with a precise timer and begins with another,
// which leaves Windows' timer as it is for most of it.
constexpr base::TimeDelta kLongWait = base::Milliseconds(200);

bool IsKey(const InputSample& sample) {
  return sample.kind == InputSampleKind::kKeyDown ||
         sample.kind == InputSampleKind::kKeyUp;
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
  // Whether the main thread is asked about a kFocus.
  bool needs_answer = false;
  const PreciseTimers precise_timers;
};

InputPlayer::InputPlayer(base::RepeatingCallback<void(InputStep)> post)
    : post_(std::move(post)) {}

InputPlayer::~InputPlayer() = default;

void InputPlayer::Start() {
  started_ = true;
  Run();
}

void InputPlayer::Play(PageInput input) {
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

void InputPlayer::Continue(uint64_t call) {
  if (!playing_ || playing_->input.call != call || !playing_->needs_answer) {
    return;
  }
  playing_->needs_answer = false;
  last_ = base::TimeTicks::Now();
  Run();
}

void InputPlayer::Stop(uint64_t call) {
  if (!playing_ || playing_->input.call != call) {
    return;
  }
  timer_.Stop();
  Skip();
  Run();
}

void InputPlayer::OnWindowClosed(uint64_t window) {
  closed_windows_.insert(window);
  if (playing_ && playing_->input.window == window) {
    timer_.Stop();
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
      if (closed_windows_.contains(playing_->input.window)) {
        Skip();
        continue;
      }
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
      const bool long_wait = due - now > kLongWait;
      timer_.Start(FROM_HERE, long_wait ? due - kLongWait / 2 : due,
                   base::BindOnce(&InputPlayer::Run, base::Unretained(this)),
                   long_wait ? base::subtle::DelayPolicy::kFlexiblePreferEarly
                             : base::subtle::DelayPolicy::kPrecise);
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
      for (WebKeyboardEvent& event : PlayKey(sample)) {
        PendingUserInput::OnEnqueue(playing_->input.window);
        Post(std::move(event));
      }
      return true;
    case InputSampleKind::kClipboard:
      Post(InputStep::SetClipboard{std::string(sample.text)});
      return true;
    case InputSampleKind::kFocus:
      playing_->needs_answer = true;
      Post(InputStep::NeedFocus{std::string(sample.text)});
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

void InputPlayer::Post(decltype(InputStep::what) what) {
  InputStep step;
  step.call = playing_->input.call;
  step.window = playing_->input.window;
  step.what = std::move(what);
  post_.Run(std::move(step));
}

void InputPlayer::Skip() {
  // Nobody types what was for an element without the focus.
  bool moves_keys = !playing_->needs_answer;
  const auto skip = [&](const InputSample& sample) {
    if (sample.kind == InputSampleKind::kFocus) {
      moves_keys = false;
    } else if (moves_keys && IsKey(sample)) {
      PlayKey(sample);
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
  End();
}

void InputPlayer::End() {
  Post(InputStep::End());
  playing_.reset();
}

}  // namespace mitto
