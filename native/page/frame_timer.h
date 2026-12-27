// What wakes a thread for its next BeginFrame, or for the input that the Page
// plays next, on time. Chrome's renderer needs no timer for either: each
// reaches it over IPC from the process that waits for the display or has the
// mouse. macOS may hold back the timers that //base sets, by some 5
// milliseconds on an idle Mac and by tens on a virtual one, so there a strict
// timer of the dispatch library wakes the thread as well.

#ifndef MITTO_PAGE_FRAME_TIMER_H_
#define MITTO_PAGE_FRAME_TIMER_H_

#include "base/functional/callback_forward.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_MAC)
#include <dispatch/dispatch.h>

#include "base/apple/scoped_dispatch_object.h"
#endif

namespace mitto {

class FrameTimer {
 public:
  // Runs its tasks on `task_runner`, whose sequence it lives on.
  explicit FrameTimer(scoped_refptr<base::SequencedTaskRunner> task_runner);

  FrameTimer(const FrameTimer&) = delete;
  FrameTimer& operator=(const FrameTimer&) = delete;

  ~FrameTimer();

  // Runs `task` at `time`, and not what it had yet to run.
  void Start(const base::Location& posted_from,
             base::TimeTicks time,
             base::OnceClosure task);

  // Runs no task until the next Start().
  void Stop();

 private:
  base::DeadlineTimer timer_;
#if BUILDFLAG(IS_MAC)
  base::apple::ScopedDispatchObject<dispatch_source_t> wake_up_;
#endif
};

}  // namespace mitto

#endif  // MITTO_PAGE_FRAME_TIMER_H_
