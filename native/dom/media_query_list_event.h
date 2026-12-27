// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSOM View's MediaQueryListEvent, which a MediaQueryList's change event is.
// A Page's lists fire none, since its Machine does not change, so only a
// page's own events have one.
//
// Upstream: third_party/blink/renderer/core/css/media_query_list_event.h

#ifndef MITTO_DOM_MEDIA_QUERY_LIST_EVENT_H_
#define MITTO_DOM_MEDIA_QUERY_LIST_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class MediaQueryList;

class MediaQueryListEvent final : public Event {
 public:
  static MediaQueryListEvent* Create(
      const std::u16string& type,
      const bindings::MediaQueryListEventInit& init);

  MediaQueryListEvent(const std::u16string& type,
                      const bindings::MediaQueryListEventInit& init);
  // The `change` of `list`, which reads what the list has at each read.
  explicit MediaQueryListEvent(MediaQueryList& list);
  ~MediaQueryListEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Media() const;
  bool Matches() const;

 private:
  // Null for one that a script made, which has the other two.
  const cppgc::Member<MediaQueryList> list_;
  const std::u16string media_;
  const bool matches_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_QUERY_LIST_EVENT_H_
