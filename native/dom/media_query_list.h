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
// CSSOM View's MediaQueryList, which matchMedia() gives: a media query list,
// written back as Chrome writes it, whether it matches the Page's window and
// machine, and its change listeners.
//
// A Page's Machine does not change while it runs, nor does its window, so a
// change event fires only in a frame, whose element gets another size or color
// scheme (media_query_matcher.h). A list with change listeners stays while its
// document does. The bindings run onchange, as they run every event handler
// attribute. The media attribute of a <source> has a list as well, with a
// listener that is no script.
//
// Upstream: third_party/blink/renderer/core/css/media_query_list.h
// Upstream: third_party/blink/renderer/core/css/media_query_list.cc
// Upstream: third_party/blink/renderer/core/css/media_query_matcher.cc

#ifndef MITTO_DOM_MEDIA_QUERY_LIST_H_
#define MITTO_DOM_MEDIA_QUERY_LIST_H_

#include <memory>
#include <string>
#include <string_view>

#include "mitto/css/media_query.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class Document;
class MediaQueryListListener;
class MediaQueryMatcher;
class Window;

// What the media features of a window read, from the Page's start: its
// Machine's display, scale, viewport and settings, but for the preferred color
// scheme of a frame, which goes by the element that holds it. The font that ex,
// ch, ic, cap and lh resolve against is the initial one, which is loaded once a
// query asks for one of them.
MediaValues MediaValuesFor(Window& window);

// MediaValuesCached: the same for what is loaded ahead of its use, which goes
// by fixed sizes in place of the initial font's, so that no font is loaded for
// it.
MediaValues CachedMediaValuesFor(Window& window);

// Whether `media` matches `window` by what `values_of`, one of the two above,
// says of it. If it goes by the viewport of a frame, that has the size of
// Blink's last frame.
bool MediaMatches(Window& window,
                  const std::u16string& media,
                  MediaValues (*values_of)(Window&));

// Whether `media`, the media attribute of an element of `document`, matches
// its window, as a MediaQueryEvaluator of the document's frame evaluates it:
// an empty one does, as does any in a document with no window.
bool MediaAttributeMatches(const Document& document,
                           const std::u16string& media);

class MediaQueryList final : public EventTarget {
 public:
  // The list of `query`, which `window` evaluates.
  static MediaQueryList* Create(Window* window, const std::u16string& query);
  // The list of `media`, the media attribute of an element of `document`, or
  // null in a document with no window.
  static MediaQueryList* CreateForAttribute(Document& document,
                                            const std::u16string& media);

  MediaQueryList(Window* window,
                 MediaQueryMatcher& matcher,
                 std::unique_ptr<MediaQuerySet> media);
  ~MediaQueryList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Media() const;
  bool Matches();
  void AddDeprecatedListener(v8::Local<v8::Object> listener);
  void RemoveDeprecatedListener(v8::Local<v8::Object> listener);

  // Of something other than a script.
  void AddListener(MediaQueryListListener& listener);
  void RemoveListener(const MediaQueryListListener& listener);
  bool HasListener() const { return !listeners_.empty(); }

  // What its matcher calls once a media feature may have changed: whether its
  // `change` is to fire. It has the matcher call its listeners.
  bool MediaFeaturesChanged();
  // Whether the answer is another than at the last call, which a script's read
  // is too, so that one which a script saw first fires no event.
  bool UpdateMatches();
  // Whether the answers so far went by the viewport.
  bool IsViewportDependent() const {
    return result_flags_.is_viewport_dependent;
  }

 protected:
  void ListenersChanged(std::u16string_view type) override;

 private:
  const cppgc::Member<Window> window_;
  const cppgc::Member<MediaQueryMatcher> matcher_;
  const std::unique_ptr<MediaQuerySet> media_;
  MediaQueryResultFlags result_flags_;
  HeapVector<MediaQueryListListener> listeners_;
  bool matches_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_QUERY_LIST_H_
