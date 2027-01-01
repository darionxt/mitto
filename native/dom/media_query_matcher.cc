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

#include "mitto/dom/media_query_matcher.h"

#include <stddef.h>

#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/media_query_list_event.h"
#include "mitto/dom/media_query_list_listener.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// The document of the element that holds the frame of `document`, or null.
Document* DocumentAround(const Document& document) {
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  return owner ? &owner->GetDocument() : nullptr;
}

// Calls `run` for the frames in `document` that have a list with a listener, or
// a frame with one in them, until it gives true. Gives whether it did.
bool AnyListeningFrameOf(const Document& document,
                         base::FunctionRef<bool(const Frame&)> run) {
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  for (size_t i = 0; frame && i < frame->ChildCount(); ++i) {
    const Frame* const child = frame->ChildAt(i);
    const Window* const child_window = child ? child->DomWindow() : nullptr;
    const Document* const child_document =
        child_window ? child_window->Document() : nullptr;
    if (!child_document) {
      continue;
    }
    const MediaQueryMatcher* const matcher =
        child_document->GetMediaQueryMatcher();
    if (((matcher && matcher->IsListenedTo()) ||
         MediaQueryMatcher::IsListenedToInFramesOf(*child_document)) &&
        run(*child)) {
      return true;
    }
  }
  return false;
}

uint64_t NextNumber() {
  static uint64_t last_number = 0;
  return ++last_number;
}

}  // namespace

MediaQueryMatcher::MediaQueryMatcher(Document& document)
    : document_(&document),
      number_(NextNumber()),
      number_of_calls_(NextNumber()) {}

MediaQueryMatcher::~MediaQueryMatcher() = default;

void MediaQueryMatcher::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(media_lists_);
  visitor->Trace(listened_to_);
  visitor->Trace(viewport_listeners_);
  visitor->Trace(changed_listeners_);
}

void MediaQueryMatcher::AddMediaQueryList(MediaQueryList& list) {
  media_lists_.PushBackInPlaceOfGone(&list);
}

void MediaQueryMatcher::ListenersChanged(MediaQueryList& list) {
  listened_to_.EraseIf(
      [&list](const MediaQueryList* each) { return each == &list; });
  if (!list.HasEventListeners(u"change") && !list.HasListener()) {
    return;
  }
  listened_to_.push_back(&list);
  if (list.HasListener()) {
    // Which feature it goes by shows only once it answers.
    AwaitNewSize();
  }
  for (Document* around = DocumentAround(*document_); around;
       around = DocumentAround(*around)) {
    around->RequestLayoutInFrame(LayoutReason::kMediaQueriesOfFrames);
  }
  if (AwaitsResize()) {
    document_->EnsureFrameScrolling().ResizeListenersChanged();
  }
}

void MediaQueryMatcher::MediaFeaturesChanged() {
  // The places of those that the collector took.
  media_lists_.EraseIf([](const MediaQueryList* list) { return !list; });
  Window* const window = document_->DefaultView();
  for (MediaQueryList* const list : media_lists_.ToVector()) {
    if (list && list->MediaFeaturesChanged() && window) {
      window->EnqueuePerFrameEvent(
          *list, *bindings::MakeGarbageCollected<MediaQueryListEvent>(*list));
    }
  }
}

void MediaQueryMatcher::UpdateAnswers() {
  for (MediaQueryList* const list : media_lists_.ToVector()) {
    if (list) {
      list->UpdateMatches();
    }
  }
}

void MediaQueryMatcher::AddViewportListener(MediaQueryListListener& listener) {
  const Window* const window = document_->DefaultView();
  if (!window || !window->IsInFrame() ||
      listener.matcher_of_viewport_ == number_) {
    return;
  }
  listener.matcher_of_viewport_ = number_;
  viewport_listeners_.push_back(&listener);
  if (viewport_listeners_.size() == 1) {
    AwaitNewSize();
  }
}

void MediaQueryMatcher::RemoveViewportListener(
    MediaQueryListListener& listener) {
  if (listener.matcher_of_viewport_ == number_) {
    listener.matcher_of_viewport_ = 0;
  }
  viewport_listeners_.EraseIf([&listener](const MediaQueryListListener* each) {
    return each == &listener;
  });
}

void MediaQueryMatcher::ViewportChanged() {
  for (size_t i = 0; i < viewport_listeners_.size(); ++i) {
    EnqueueListener(*viewport_listeners_[i]);
  }
}

void MediaQueryMatcher::EnqueueListener(MediaQueryListListener& listener) {
  const Window* const window = document_->DefaultView();
  AnimationFrameController* const frames =
      window ? window->GetAnimationFrames() : nullptr;
  if (!frames || listener.calls_ == number_of_calls_) {
    return;
  }
  listener.calls_ = number_of_calls_;
  changed_listeners_.push_back(&listener);
  if (changed_listeners_.size() == 1) {
    frames->EnqueueMediaQueryListeners(base::BindOnce(
        [](const cppgc::WeakPersistent<MediaQueryMatcher>& matcher) {
          if (matcher) {
            matcher->CallListeners();
          }
        },
        cppgc::WeakPersistent<MediaQueryMatcher>(this)));
  }
}

void MediaQueryMatcher::CallListeners() {
  const auto listeners = changed_listeners_.ToVector();
  changed_listeners_.clear();
  number_of_calls_ = NextNumber();
  for (MediaQueryListListener* const listener : listeners) {
    listener->NotifyMediaQueryChanged();
  }
}

void MediaQueryMatcher::AwaitNewSize() {
  if (Window* const window = document_->DefaultView()) {
    // Without it, the first size would count as one that it knew already.
    window->AwaitFirstLayoutSize();
  }
  if (Document* const around = DocumentAround(*document_)) {
    around->RequestLayoutInFrame(LayoutReason::kSizesOfFrames);
  }
}

bool MediaQueryMatcher::AwaitsResize() const {
  for (size_t i = 0; i < listened_to_.size(); ++i) {
    if (listened_to_[i]->HasEventListeners(u"change") &&
        listened_to_[i]->IsViewportDependent()) {
      return true;
    }
  }
  return false;
}

bool MediaQueryMatcher::HasListenerOfViewport() const {
  if (!viewport_listeners_.empty()) {
    return true;
  }
  for (size_t i = 0; i < listened_to_.size(); ++i) {
    if (listened_to_[i]->HasListener() &&
        listened_to_[i]->IsViewportDependent()) {
      return true;
    }
  }
  return false;
}

// static
bool MediaQueryMatcher::IsListenedToInFramesOf(const Document& document) {
  return AnyListeningFrameOf(document, [](const Frame&) { return true; });
}

// static
void MediaQueryMatcher::UpdateStylesOfFramesIn(Document& document) {
  AnyListeningFrameOf(document, [&document](const Frame& frame) {
    if (HTMLFrameOwnerElement* const owner = frame.Owner()) {
      document.UpdateStyleAndLayoutTreeForElement(*owner);
    }
    return false;
  });
}

}  // namespace mitto
