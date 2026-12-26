#include "mitto/page/frame_timer.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/functional/callback_helpers.h"

namespace mitto {

FrameTimer::FrameTimer(scoped_refptr<base::SequencedTaskRunner> task_runner) {
#if BUILDFLAG(IS_MAC)
  wake_up_.reset(dispatch_source_create(
      DISPATCH_SOURCE_TYPE_TIMER, 0, DISPATCH_TIMER_STRICT,
      dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0)));
  CHECK(wake_up_);
  // The thread runs what is due once a task wakes it. The handler's block has
  // a reference of its own, as it may run until the source is cancelled.
  const scoped_refptr<base::SequencedTaskRunner> thread = task_runner;
  dispatch_source_set_event_handler(wake_up_.get(), ^{
    thread->PostTask(FROM_HERE, base::DoNothing());
  });
  dispatch_source_set_timer(wake_up_.get(), DISPATCH_TIME_FOREVER,
                            DISPATCH_TIME_FOREVER, 0);
  dispatch_activate(wake_up_.get());
#endif
  timer_.SetTaskRunner(std::move(task_runner));
}

FrameTimer::~FrameTimer() {
#if BUILDFLAG(IS_MAC)
  dispatch_source_cancel(wake_up_.get());
#endif
}

void FrameTimer::Start(const base::Location& posted_from,
                       base::TimeTicks time,
                       base::OnceClosure task) {
  timer_.Start(posted_from, time, std::move(task),
               base::subtle::DelayPolicy::kPrecise);
#if BUILDFLAG(IS_MAC)
  const base::TimeDelta delay =
      std::max(time - base::TimeTicks::Now(), base::TimeDelta());
  dispatch_source_set_timer(
      wake_up_.get(), dispatch_time(DISPATCH_TIME_NOW, delay.InNanoseconds()),
      DISPATCH_TIME_FOREVER, 0);
#endif
}

void FrameTimer::Stop() {
  timer_.Stop();
#if BUILDFLAG(IS_MAC)
  dispatch_source_set_timer(wake_up_.get(), DISPATCH_TIME_FOREVER,
                            DISPATCH_TIME_FOREVER, 0);
#endif
}

}  // namespace mitto
