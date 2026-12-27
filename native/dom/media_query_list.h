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
// A Page's Machine does not change while it runs, nor does its window, so no
// change event is ever fired, as none would be in Chrome on that machine, but
// for one in a frame whose element gets another color scheme. The
// listeners are kept as an EventTarget keeps them. Blink also keeps a list
// with change listeners alive while its document is, which matters only to a
// WeakRef; here the collector takes it once nothing else holds it. The
// bindings run onchange, as they run every event handler attribute.
//
// Upstream: third_party/blink/renderer/core/css/media_query_list.h
// Upstream: third_party/blink/renderer/core/css/media_query_list.cc
// Upstream: third_party/blink/renderer/core/css/media_query_matcher.cc

#ifndef MITTO_DOM_MEDIA_QUERY_LIST_H_
#define MITTO_DOM_MEDIA_QUERY_LIST_H_

#include <memory>
#include <string>

#include "mitto/css/media_query.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/event_target.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class Document;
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

  MediaQueryList(Window* window, std::unique_ptr<MediaQuerySet> media);
  ~MediaQueryList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Media() const;
  bool Matches() const;
  void AddDeprecatedListener(v8::Local<v8::Object> listener);
  void RemoveDeprecatedListener(v8::Local<v8::Object> listener);

 private:
  cppgc::Member<Window> window_;
  const std::unique_ptr<MediaQuerySet> media_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_QUERY_LIST_H_
