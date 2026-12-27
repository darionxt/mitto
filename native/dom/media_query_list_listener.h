// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// What hears of a media query or of a frame's viewport without an event, in the
// step of a frame that has the `change` events of media queries, before them:
// an image, and a <source> in a <picture>.
//
// Upstream: third_party/blink/renderer/core/css/media_query_list_listener.h

#ifndef MITTO_DOM_MEDIA_QUERY_LIST_LISTENER_H_
#define MITTO_DOM_MEDIA_QUERY_LIST_LISTENER_H_

#include <stdint.h>

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class MediaQueryListListener
    : public cppgc::GarbageCollected<MediaQueryListListener> {
 public:
  MediaQueryListListener(const MediaQueryListListener&) = delete;
  MediaQueryListListener& operator=(const MediaQueryListListener&) = delete;
  virtual ~MediaQueryListListener() = default;

  virtual void NotifyMediaQueryChanged() = 0;
  virtual void Trace(cppgc::Visitor* visitor) const {}

 protected:
  MediaQueryListListener() = default;

 private:
  friend class MediaQueryMatcher;

  // The number of the matcher that it last came to hear of the viewport from,
  // and that of the calls that it last waited for: whether a matcher has it
  // already, without a search. Blink's matcher has sets.
  uint64_t matcher_of_viewport_ = 0;
  uint64_t calls_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_QUERY_LIST_LISTENER_H_
