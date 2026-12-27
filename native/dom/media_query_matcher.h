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
// The MediaQueryLists of a document, which hear through it of the media
// features that change, and fire their `change` events in its next frame, and
// the images whose source goes by the viewport. A Machine keeps its display and
// its settings while a Page lives, so what changes is the viewport of a frame's
// document and the color scheme that it prefers, which go by the element that
// holds the frame.
//
// Upstream: third_party/blink/renderer/core/css/media_query_matcher.h
// Upstream: third_party/blink/renderer/core/css/media_query_matcher.cc

#ifndef MITTO_DOM_MEDIA_QUERY_MATCHER_H_
#define MITTO_DOM_MEDIA_QUERY_MATCHER_H_

#include <stdint.h>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class MediaQueryList;
class MediaQueryListListener;

class MediaQueryMatcher final
    : public cppgc::GarbageCollected<MediaQueryMatcher> {
 public:
  explicit MediaQueryMatcher(Document& document);
  ~MediaQueryMatcher();

  void Trace(cppgc::Visitor* visitor) const;

  void AddMediaQueryList(MediaQueryList& list);
  // The `change` listeners of `list` changed, or its MediaQueryListListeners.
  // While it has any, the matcher holds it, as Blink's HasPendingActivity()
  // does, and the frames of the documents around this one call
  // UpdateStylesOfFramesIn().
  void ListenersChanged(MediaQueryList& list);
  // Queues an event for each list with another answer than before that has a
  // listener for it. It runs no script, and updates no styles.
  void MediaFeaturesChanged();
  // Has each list answer again, but queues no event.
  void UpdateAnswers();

  // `listener` hears of each new size of the viewport of a frame. That of the
  // page's top-level document never changes.
  void AddViewportListener(MediaQueryListListener& listener);
  void RemoveViewportListener(MediaQueryListListener& listener);
  void ViewportChanged();
  // Document::EnqueueMediaQueryChangeListeners(): calls `listener` in the
  // document's next frame, once.
  void EnqueueListener(MediaQueryListListener& listener);

  bool IsListenedTo() const { return !listened_to_.empty(); }
  // Whether a list with a `change` listener goes by the viewport, so that the
  // document around a frame has to be laid out for it.
  bool AwaitsResize() const;
  // The same for a MediaQueryListListener, which needs no layout of this
  // document.
  bool HasListenerOfViewport() const;
  // Whether a list of a document in a frame of `document`, or in one of the
  // frames in that, has a listener.
  static bool IsListenedToInFramesOf(const Document& document);
  // Brings the styles of the elements up to date that hold those frames of
  // `document`, by which the answers in them go. Blink's frame does so with
  // every style.
  static void UpdateStylesOfFramesIn(Document& document);

 private:
  // ScriptedAnimationController::CallMediaQueryListListeners().
  void CallListeners();
  // The document around has to be laid out for a MediaQueryListListener.
  void AwaitNewSize();

  const cppgc::Member<Document> document_;
  // Its own, and that of the next calls of its listeners. No two are the same.
  const uint64_t number_;
  uint64_t number_of_calls_;
  // In the order they were made.
  WeakHeapVector<MediaQueryList> media_lists_;
  HeapVector<MediaQueryList> listened_to_;
  // Held as Blink holds them, so that an img that listens stays, in or out of
  // the document.
  HeapVector<MediaQueryListListener> viewport_listeners_;
  // Those that wait for the next frame.
  HeapVector<MediaQueryListListener> changed_listeners_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_QUERY_MATCHER_H_
