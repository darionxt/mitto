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

#include "base/functional/function_ref.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/media_query_list_event.h"
#include "mitto/dom/window.h"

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

}  // namespace

MediaQueryMatcher::MediaQueryMatcher(Document& document)
    : document_(&document) {}

MediaQueryMatcher::~MediaQueryMatcher() = default;

void MediaQueryMatcher::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  media_lists_.Trace(visitor);
  listened_to_.Trace(visitor);
}

void MediaQueryMatcher::AddMediaQueryList(MediaQueryList& list) {
  media_lists_.PushBackInPlaceOfGone(&list);
}

void MediaQueryMatcher::ListenersChanged(MediaQueryList& list) {
  listened_to_.EraseIf(
      [&list](const MediaQueryList* each) { return each == &list; });
  if (!list.HasEventListeners(u"change")) {
    return;
  }
  listened_to_.push_back(&list);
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
      list->MediaFeaturesChanged();
    }
  }
}

bool MediaQueryMatcher::AwaitsResize() const {
  for (size_t i = 0; i < listened_to_.size(); ++i) {
    if (listened_to_[i]->IsViewportDependent()) {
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
