// Plays what a caller types in the Page's windows, on the Page program's I/O
// thread, so that each key comes at its time whatever the main thread does, as
// a person's comes from Chrome's browser process. One keyboard serves every
// window, and one call plays after the other.
//
// Each sample goes to the main thread as a step of its own, whose task is of
// the queue that Blink's main thread scheduler gives input.

#ifndef MITTO_PAGE_INPUT_PLAYER_H_
#define MITTO_PAGE_INPUT_PLAYER_H_

#include <stdint.h>

#include <deque>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "base/functional/callback.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mitto/dom/machine_keyboard.h"
#include "mitto/dom/machine_mouse.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/input_messages.h"
#include "mitto/page/frame_timer.h"
#include "mitto/page/precise_timers.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"

namespace mitto {

// What the main thread does for one sample of a call, or at its end.
struct InputStep {
  // The time of a pause has come, or of a move outside the viewport, or a call
  // ends that plays nothing more, which only finds out whether the window is
  // still there.
  struct Pause {};
  // A move in the viewport that Chrome's browser process keeps to itself. It
  // finds that out too, and shows the cursor.
  struct KeptMove {};
  struct SetClipboard {
    std::string text;
  };
  // The player waits until Continue() or Stop() answers.
  struct NeedFocus {
    std::string selector;
  };
  // The call can't go on, and nothing of what is left of it comes.
  struct Refuse {
    PageInputOutcome outcome;
    std::string why;
  };
  // An event of the mouse in `window`, or one that is not the call's own and
  // whose window may have closed: in the window that the mouse leaves for that
  // of the call or that holds it by a button, or behind a press or a release,
  // for no call at all.
  struct Mouse {
    WebMouseEvent event;
    bool may_have_closed = false;
    // MachineMouse::Report's.
    bool comes_twice = false;
  };
  // The wheel turns over `window`.
  struct Wheel {
    WebMouseWheelEvent event;
  };
  // It was a Mouse or a Wheel, which has gone out with one before it, but for
  // the raw update of a Mouse if `has_raw_update`.
  struct Joined {
    bool has_raw_update = false;
  };
  // No input, but a kLocate, which comes behind no call: where is the first
  // element that `selector` matches?
  struct Locate {
    std::string selector;
    // In the pixels of the display, and nothing for a mouse outside the
    // viewport of the step's window.
    gfx::Size viewport;
    std::optional<gfx::Point> mouse;
    // When the main thread stops to wait for the end of a scroll, once it has
    // begun to.
    base::TimeTicks deadline;
  };

  InputStep();
  InputStep(InputStep&&);
  InputStep& operator=(InputStep&&);
  ~InputStep();

  uint64_t call = 0;
  uint64_t window = 0;
  // Of the last step of a call, the window that the call is for, whose end is a
  // part of this step. In a task of its own it could come after the window has
  // closed, which this step may bring about.
  std::optional<uint64_t> ends_in;
  std::variant<Pause,
               KeptMove,
               WebKeyboardEvent,
               SetClipboard,
               NeedFocus,
               Refuse,
               Mouse,
               Wheel,
               Joined,
               Locate>
      what;
};

class InputPlayer {
 public:
  // `post` hands a step to the main thread.
  explicit InputPlayer(base::RepeatingCallback<void(InputStep)> post);
  InputPlayer(const InputPlayer&) = delete;
  InputPlayer& operator=(const InputPlayer&) = delete;
  ~InputPlayer();

  // The main thread has its windows, which are on `display`, and takes steps
  // from now on.
  void Start(const MachineMouse::Display& display);
  // Plays `input`, whose samples InputSamplesRefusal() found nothing wrong
  // with, once the calls before it have played.
  void Play(PageInput input);
  // Hands `locate` on with where the mouse is now.
  void Locate(PageLocate locate);

  // The main thread's answers. An element that `call` waits for has the focus,
  // so it goes on, and the next wait counts from now.
  void Continue(uint64_t call);
  // `call` has failed, and the page gets nothing of what is left of it.
  void Stop(uint64_t call);

  // The Page's window `window` has closed, which ends its calls at once, those
  // that wait for another window's call too.
  void OnWindowClosed(uint64_t window);

 private:
  struct Playing;

  // Plays every sample that is due, of one call after the other, and sets the
  // timer for the next one.
  void Run();
  // Whether the player goes on with the samples behind it at once.
  bool PlaySample(const InputSample& sample);
  // The events of a kKeyDown or kKeyUp.
  std::vector<WebKeyboardEvent> PlayKey(const InputSample& sample);
  void PlayMouseMove(const gfx::Point& place);
  void PlayMouseButton(const InputSample& sample);
  void PlayMouseWheel(const InputSample& sample);
  // Behind a press or a release: Windows says again where the mouse is.
  void SettleMouse();
  void PostReports(const std::vector<MachineMouse::Report>& reports,
                   uint64_t call,
                   std::optional<uint64_t> window);
  void Post(decltype(InputStep::what) what);
  // Holds `step` back until the next one, PostHeld() or End().
  void Hold(InputStep step);
  void PostHeld();
  // Ends the call that plays, as it can't go on.
  void Refuse(PageInputOutcome outcome, std::string why);
  // Ends the call that plays without what is left of it. A key or a button that
  // it has pressed and would let go goes up, but not for the page.
  void Skip();
  // Ends the call that plays, with the step that is held back if there is one.
  void End();
  // Ends `input`, which plays nothing more.
  void PostEnd(const PageInput& input);

  const base::RepeatingCallback<void(InputStep)> post_;
  bool started_ = false;
  MachineKeyboard keyboard_;
  MachineMouse mouse_;
  std::deque<PageInput> waiting_;
  // Those that came before Start().
  std::vector<PageLocate> waiting_locates_;
  std::unique_ptr<Playing> playing_;
  // The last step of the sample that is being played, which may be the call's.
  std::optional<InputStep> held_;
  std::set<uint64_t> closed_windows_;
  // When the last sample was played, or a call ended before its last one, or
  // the call after it came, or the first call of all.
  base::TimeTicks last_;
  // Wakes the thread for the next sample, on time, and one that need not be on
  // time for most of a long wait before it.
  FrameTimer timer_;
  base::DeadlineTimer long_wait_timer_;
  base::DeadlineTimer settle_timer_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_INPUT_PLAYER_H_
