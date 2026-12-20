// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2007 Rob Buis (buis@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. ALl rights reserved.
// Copyright (C) 2006, 2007 Rob Buis
// Copyright (C) 2008 Apple, Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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

#include "mitto/dom/html_style_element.h"

#include <string_view>

#include "base/functional/bind.h"
#include "base/strings/string_split.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_style_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

void FireSimpleEvent(EventTarget& target, const std::u16string& type) {
  bindings::EventInit init;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  target.DispatchEvent(event);
}

}  // namespace

// static
HTMLStyleElement* HTMLStyleElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLStyleElement>(document);
}

HTMLStyleElement::HTMLStyleElement(Document& document)
    : HTMLElement(document, u"style") {}

HTMLStyleElement::~HTMLStyleElement() = default;

const bindings::WrapperTypeInfo* HTMLStyleElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLStyleElement::kWrapperTypeInfo;
}

void HTMLStyleElement::Trace(cppgc::Visitor* visitor) const {
  StyleElement::Trace(visitor);
  HTMLElement::Trace(visitor);
}

Node::InsertionNotificationRequest HTMLStyleElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  DidInsert();
  return InsertionNotificationRequest::kInsertionDone;
}

void HTMLStyleElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  DidRemove(insertion_point);
}

void HTMLStyleElement::ChildrenChanged(ChildrenChangeType type,
                                       Node& child,
                                       bool by_parser) {
  HTMLElement::ChildrenChanged(type, child, by_parser);
  DidChangeChildren();
}

void HTMLStyleElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  DidChangeAttribute(name.local_name, new_value);
  if (name.local_name == u"blocking") {
    DidChangeBlocking();
  }
}

Element& HTMLStyleElement::StyleNode() {
  return *this;
}

bool HTMLStyleElement::IsPotentiallyRenderBlocking() const {
  if (const std::u16string* blocking = FindAttribute(u"blocking")) {
    for (const std::u16string_view token :
         base::SplitStringPiece(*blocking, u" \t\n\f\r", base::KEEP_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      if (token == u"render") {
        return true;
      }
    }
  }
  return CreatedByParser();
}

void HTMLStyleElement::NotifyLoadedSheet(bool error) {
  Document& document = GetDocument();
  // The old document of a window that a navigation has replaced fires
  // nothing. One of no window, as DOMImplementation and DOMParser make,
  // fires from the tasks of the window whose script made it, as Blink's
  // Document::GetTaskRunner() takes its execution context's.
  Window* const window = document.DefaultView();
  if (window &&
      (!window->HasContext() || &window->GetDocument() != &document)) {
    return;
  }
  WindowTasks* const tasks = document.GetTasks();
  if (!tasks) {
    return;
  }
  // From the networking task source, so that the sheet applies before the
  // next script loads, holding a window's load event back until it fires.
  const bool delays_load_event = window != nullptr;
  if (delays_load_event) {
    document.IncrementLoadEventDelayCount();
  }
  tasks->PostTask(
      TaskType::kNetworking,
      base::BindOnce(
          [](const cppgc::Persistent<HTMLStyleElement>& style,
             const cppgc::WeakPersistent<Document>& document, bool error,
             bool delays_load_event) {
            FireSimpleEvent(*style, error ? u"error" : u"load");
            if (delays_load_event && document) {
              document->DecrementLoadEventDelayCountAndCheckLoadEvent();
            }
          },
          cppgc::Persistent<HTMLStyleElement>(this),
          cppgc::WeakPersistent<Document>(&document), error,
          delays_load_event));
}

}  // namespace mitto
