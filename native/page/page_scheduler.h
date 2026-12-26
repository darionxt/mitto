// Copyright 2023 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Page's main thread scheduler: its event loop, a SequenceManager on the
// main thread with Blink's eleven task priorities. A page's tasks go to the
// queues that Blink's frame scheduler makes for the traits of each task type,
// each at the priority that it gives them, beside the queues of
// scheduler.postTask(), V8's queue, that of the user's input, the
// compositor's, where frames begin at the display's refresh rate, a default
// queue for what belongs to no frame, a
// control queue before them all and an idle queue after them, whose idle
// periods start as soon as the Page runs, as Blink's do once a page expects no
// frames. Tasks run in the order of their queues' priorities, and in the order
// they were ready among queues of one priority. After a key or a button of the
// user's that made the page ask for a frame, the page's queues wait for it.
//
// Upstream: third_party/blink/renderer/platform/scheduler/common/task_priority.cc
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/main_thread_scheduler_impl.cc
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/frame_scheduler_impl.cc
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/frame_task_queue_controller.cc
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/user_model.h
// Upstream: base/task/single_thread_task_executor.cc

#ifndef MITTO_PAGE_PAGE_SCHEDULER_H_
#define MITTO_PAGE_PAGE_SCHEDULER_H_

#include <array>
#include <memory>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/task/sequence_manager/sequence_manager.h"
#include "base/task/sequence_manager/task_queue.h"
#include "base/task/single_thread_task_runner.h"
#include "base/timer/timer.h"
#include "mitto/dom/event_loop.h"
#include "mitto/page/begin_frame_source.h"
#include "mitto/page/idle_helper.h"

namespace mitto {

class PageScheduler final : public EventLoop {
 public:
  // The queues that Blink's FrameTaskQueueController makes for a frame, one
  // for each set of traits that its task types have, and those of the main
  // thread that a Page's tasks reach.
  enum class FrameQueue {
    kLoading,
    kLoadingControl,
    kRenderBlockingLoading,
    kLowPriorityScriptExecution,
    kThrottleable,
    kDeferrable,
    kPausable,
    kInternalScriptContinuation,
    kUnpausable,
    kFreezable,
    kInspector,
  };

  // Binds itself to the current thread, whose default task runner is its
  // default queue's, and becomes the DOM's event loop.
  PageScheduler();

  PageScheduler(const PageScheduler&) = delete;
  PageScheduler& operator=(const PageScheduler&) = delete;

  ~PageScheduler() override;

  // The default queue's task runner, for what belongs to no frame, as Blink's
  // main thread scheduler has one for IPC.
  const scoped_refptr<base::SingleThreadTaskRunner>& task_runner() const;
  // V8's own tasks, as gin posts them for Chrome's renderers.
  scoped_refptr<base::SingleThreadTaskRunner> V8TaskRunner() const;
  // The queue of the user's input, before which only the control queue goes.
  scoped_refptr<base::SingleThreadTaskRunner> InputTaskRunner() const;
  // The compositor's queue, which TaskType::kMainThreadTaskQueueCompositor
  // posts to, for what begins a frame to raise its priority as Blink's main
  // thread scheduler does when rendering starves.
  base::sequence_manager::TaskQueue* CompositorTaskQueue() const;

  // EventLoop:
  scoped_refptr<base::SingleThreadTaskRunner> TaskRunner(
      TaskType type) override;
  scoped_refptr<base::SingleThreadTaskRunner> TaskRunner(Queue queue) override;
  void PostIdleTask(const base::Location& from_here, IdleTask task) override;
  void RequestBeginFrame(BeginFrameCallback begin_frame) override;
  void DidHandleDiscreteInput() override;
  void SetRefreshRate(int hertz) override;

 private:
  // Whether the frame's queues, scheduler.postTask()'s and the idle one wait
  // for the frame that follows the user's input.
  void SetTasksDeferred(bool deferred);

  static constexpr size_t kWebSchedulingQueueCount =
      static_cast<size_t>(Queue::kBackgroundContinuation) + 1;
  static constexpr size_t kFrameQueueCount =
      static_cast<size_t>(FrameQueue::kInspector) + 1;

  std::unique_ptr<base::sequence_manager::SequenceManager> sequence_manager_;
  base::sequence_manager::TaskQueue::Handle default_queue_;
  base::sequence_manager::TaskQueue::Handle v8_queue_;
  base::sequence_manager::TaskQueue::Handle input_queue_;
  base::sequence_manager::TaskQueue::Handle compositor_queue_;
  std::array<base::sequence_manager::TaskQueue::Handle, kFrameQueueCount>
      frame_queues_;
  std::array<base::sequence_manager::TaskQueue::Handle,
             kWebSchedulingQueueCount>
      web_scheduling_queues_;
  base::sequence_manager::TaskQueue::Handle control_queue_;
  base::sequence_manager::TaskQueue::Handle idle_queue_;
  std::unique_ptr<IdleHelper> idle_helper_;
  std::unique_ptr<BeginFrameSource> begin_frame_source_;
  // Those of the queues that wait.
  std::vector<
      std::unique_ptr<base::sequence_manager::TaskQueue::QueueEnabledVoter>>
      deferrable_queues_;
  // Runs while they do, and ends it.
  base::OneShotTimer input_response_timer_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_SCHEDULER_H_
