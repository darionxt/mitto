// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The frames that the Page begins, as Chrome on Windows begins them for a
// visible page that asks for one: at the vsyncs of the display, each a period
// apart that Chrome works out from the display's refresh rate.
//
// A frame that is asked for while frames are not coming is a missed one, as
// Viz sends a compositor that starts to observe it: it begins at once, with the
// time of the last vsync. While they come, each frame begins with the first
// BeginFrame that reaches the compositor after the last frame ended, or at once
// with one that reached it while the last frame ran, if that frame ended before
// the vsync after that BeginFrame's, and they stop coming with the next one
// after a frame that asked for no other. Each
// frame runs as a task of the compositor's queue, which waits behind a frame
// that has not run yet, so a busy main thread runs a frame late with the time
// of the vsync it was sent for. The queue has the normal priority, and a very
// high one once a task ends 100 milliseconds or more after the last frame,
// until the next frame, as Blink keeps rendering from starving. The idle
// periods end as a frame begins, and a short one lasts until the next vsync
// after it, until long ones start again once frames stop.
//
// Chrome's renderer hears of each BeginFrame over IPC. The Page wakes for one
// with a timer instead (see frame_timer.h), and on Windows asks for timers of
// a millisecond while frames come, since the default there is 15.6.
//
// Upstream: ui/gl/vsync_provider_win.cc
// Upstream: ui/gl/vsync_thread_win.cc
// Upstream: components/viz/service/frame_sinks/external_begin_frame_source_win.cc
// Upstream: components/viz/common/frame_sinks/begin_frame_source.cc
// Upstream: cc/scheduler/scheduler.cc
// Upstream: cc/scheduler/scheduler_state_machine.cc
// Upstream: cc/trees/proxy_main.cc
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/main_thread_scheduler_impl.cc

#ifndef MITTO_PAGE_BEGIN_FRAME_SOURCE_H_
#define MITTO_PAGE_BEGIN_FRAME_SOURCE_H_

#include <optional>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/task/sequence_manager/sequence_manager.h"
#include "base/task/sequence_manager/task_queue.h"
#include "base/task/task_observer.h"
#include "base/time/time.h"
#include "mitto/dom/event_loop.h"
#include "mitto/page/frame_timer.h"
#include "mitto/page/precise_timers.h"

namespace mitto {

class IdleHelper;

class BeginFrameSource final : public base::TaskObserver {
 public:
  // How long after its vsync a frame's callbacks start on an idle thread,
  // and how long after the request a missed frame's do, which no vsync waits
  // for. Read from Chrome 157.0.8103.51 on macOS, headless: medians of 1.2 and
  // 0.15 milliseconds.
  static constexpr base::TimeDelta kBeginFrameLatency =
      base::Microseconds(1200);
  static constexpr base::TimeDelta kMissedBeginFrameLatency =
      base::Microseconds(150);

  // The display's vsyncs, a vsync and the period between two, as the Page's
  // frames have them, which a dedicated worker's frames follow too.
  struct VSync {
    base::TimeTicks timebase;
    base::TimeDelta interval;

    // The vsync at or before `time`, and the first one after it.
    base::TimeTicks LastAtOrBefore(base::TimeTicks time) const;
    base::TimeTicks NextAfter(base::TimeTicks time) const;
  };
  // The display's, as the last refresh rate set them. Any thread.
  static VSync DisplayVSync();

  // The priorities of the compositor's queue: its own, and the one that it
  // has while rendering starves.
  struct Priorities {
    base::sequence_manager::TaskQueue::QueuePriority normal;
    base::sequence_manager::TaskQueue::QueuePriority starved;
  };

  // Runs frames on `compositor_queue` of `sequence_manager`, and starts and
  // ends `idle_helper`'s idle periods. All of them must outlive it.
  // `did_process_frame` runs after the task of each frame.
  BeginFrameSource(base::sequence_manager::SequenceManager* sequence_manager,
                   base::sequence_manager::TaskQueue* compositor_queue,
                   Priorities priorities,
                   IdleHelper* idle_helper,
                   base::RepeatingClosure did_process_frame);

  BeginFrameSource(const BeginFrameSource&) = delete;
  BeginFrameSource& operator=(const BeginFrameSource&) = delete;

  ~BeginFrameSource() override;

  // Sets the display's refresh rate, from 24 to 1000 hertz.
  void SetRefreshRate(int hertz);
  void RequestBeginFrame(EventLoop::BeginFrameCallback begin_frame);
  // Whether a frame that has yet to begin has been asked for.
  bool HasRequest() const { return !requests_.empty(); }

  // base::TaskObserver:
  void WillProcessTask(const base::PendingTask& pending_task,
                       bool was_blocked_or_low_priority) override;
  void DidProcessTask(const base::PendingTask& pending_task) override;

 private:
  // The vsync at or before `time`, and the first one after it.
  base::TimeTicks LastVSyncAtOrBefore(base::TimeTicks time) const;
  base::TimeTicks NextVSyncAfter(base::TimeTicks time) const;
  // The vsync of the first BeginFrame after the last frame's that reaches the
  // compositor after `time`.
  base::TimeTicks NextBeginFrameAfter(base::TimeTicks time) const;
  // Posts the next frame, for the vsync at `frame_time`, to arrive at
  // `arrival`.
  void PostFrame(base::TimeTicks frame_time, base::TimeTicks arrival);
  void BeginFrame(base::TimeTicks frame_time);
  // Starts or stops frames coming at each vsync.
  void SetObserving(bool observing);
  // At the vsync after a frame that asked for no other.
  void StopObservingIfIdle();

  const raw_ptr<base::sequence_manager::SequenceManager> sequence_manager_;
  const raw_ptr<base::sequence_manager::TaskQueue> compositor_queue_;
  const Priorities priorities_;
  const raw_ptr<IdleHelper> idle_helper_;
  const base::RepeatingClosure did_process_frame_;
  // A vsync, and the period between two.
  base::TimeTicks vsync_timebase_;
  base::TimeDelta vsync_interval_;
  // What the next frame runs.
  std::vector<EventLoop::BeginFrameCallback> requests_;
  // Whether frames come, at each vsync, as when a compositor observes them, and
  // what its timers wake by on Windows while they do.
  bool observing_ = false;
  std::optional<PreciseTimers> precise_timers_;
  // Whether a frame has been posted and has not begun.
  bool frame_posted_ = false;
  // Whether a frame runs its callbacks now.
  bool in_frame_ = false;
  // The time of the last frame that began.
  base::TimeTicks last_frame_time_;
  // When the last frame's task ended, the start if there was none, and whether
  // the current task is a frame.
  base::TimeTicks last_frame_end_;
  bool current_task_is_frame_ = false;
  bool rendering_starved_ = false;
  // What wakes the main thread for the next frame, and for the BeginFrame that
  // stops them, each on the compositor's queue.
  FrameTimer frame_timer_;
  FrameTimer stop_observing_timer_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_BEGIN_FRAME_SOURCE_H_
