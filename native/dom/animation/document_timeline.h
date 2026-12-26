// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The timeline of a document, which goes by the document's animation clock.
//
// Upstream: third_party/blink/renderer/core/animation/document_timeline.h
// Upstream: third_party/blink/renderer/core/animation/document_timeline.cc

#ifndef MITTO_DOM_ANIMATION_DOCUMENT_TIMELINE_H_
#define MITTO_DOM_ANIMATION_DOCUMENT_TIMELINE_H_

#include <stdint.h>

#include <optional>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/animation/animation_timeline.h"

namespace mitto {

// https://drafts.csswg.org/web-animations-1/#the-documenttimeline-interface
class DocumentTimeline final : public AnimationTimeline {
 public:
  static DocumentTimeline* Create(
      const bindings::DocumentTimelineOptions& options);

  explicit DocumentTimeline(Document& document,
                            base::TimeDelta origin_time = base::TimeDelta());
  ~DocumentTimeline() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // AnimationTimeline: a timeline is active while its document has a page.
  bool IsActive() const override;
  bool IsMonotonicallyIncreasing() const override;
  std::optional<base::TimeDelta> CurrentTimeDelta() override;
  void ScheduleNextService() override;
  bool WaitsToWake() const override;

  // When the timeline's time was 0: the start of the navigation that loaded
  // the document, moved by the timeline's origin.
  base::TimeTicks ZeroTime() const;

 private:
  // Has a frame come after `delay`, unless one comes earlier.
  void WakeAfter(base::TimeDelta delay);
  void CancelWakeUp();
  void Wake(uint64_t wake_up);

  const base::TimeDelta origin_time_;
  // The task that asks for the frame, and when it does. One that another has
  // taken the place of does nothing.
  uint64_t last_wake_up_ = 0;
  std::optional<base::TimeTicks> wake_up_time_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_DOCUMENT_TIMELINE_H_
