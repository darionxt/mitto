// Copyright (C) 2004, 2005 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2006 Apple Inc. All rights reserved.
// Copyright (C) 2009 Cameron McCormack <cam@mcc.id.au>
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

#include "mitto/dom/svg_style_element.h"

#include "base/functional/bind.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_style_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

// static
SVGStyleElement* SVGStyleElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<SVGStyleElement>(document);
}

SVGStyleElement::SVGStyleElement(Document& document)
    : SVGElement(document, u"style") {}

SVGStyleElement::~SVGStyleElement() = default;

const bindings::WrapperTypeInfo* SVGStyleElement::GetWrapperTypeInfo() const {
  return &bindings::V8SVGStyleElement::kWrapperTypeInfo;
}

void SVGStyleElement::Trace(cppgc::Visitor* visitor) const {
  StyleElement::Trace(visitor);
  SVGElement::Trace(visitor);
}

std::u16string SVGStyleElement::Type() const {
  return ReflectedStringAttribute(u"type");
}

void SVGStyleElement::SetType(const std::u16string& type) {
  SetReflectedStringAttribute(u"type", type);
}

std::u16string SVGStyleElement::Media() const {
  return ReflectedStringAttribute(u"media");
}

void SVGStyleElement::SetMedia(const std::u16string& media) {
  SetReflectedStringAttribute(u"media", media);
}

std::u16string SVGStyleElement::Title() const {
  return ReflectedStringAttribute(u"title");
}

void SVGStyleElement::SetTitle(const std::u16string& title) {
  SetReflectedStringAttribute(u"title", title);
}

Node::InsertionNotificationRequest SVGStyleElement::InsertedInto(
    Node& insertion_point) {
  SVGElement::InsertedInto(insertion_point);
  DidInsert();
  return InsertionNotificationRequest::kInsertionDone;
}

void SVGStyleElement::RemovedFrom(Node& insertion_point) {
  SVGElement::RemovedFrom(insertion_point);
  DidRemove(insertion_point);
}

void SVGStyleElement::ChildrenChanged(ChildrenChangeType type,
                                      Node& child,
                                      bool by_parser) {
  SVGElement::ChildrenChanged(type, child, by_parser);
  DidChangeChildren();
}

void SVGStyleElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  SVGElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri) {
    DidChangeAttribute(name.local_name, new_value);
  }
}

Element& SVGStyleElement::StyleNode() {
  return *this;
}

void SVGStyleElement::NotifyLoadedSheet(bool error) {
  if (!error) {
    return;
  }
  Document& document = GetDocument();
  // The old document of a window that a navigation has replaced fires nothing,
  // as an HTML style element's.
  Window* const window = document.DefaultView();
  WindowTasks* const tasks =
      window && (!window->HasContext() || &window->GetDocument() != &document)
          ? nullptr
          : document.GetTasks();
  if (!tasks) {
    return;
  }
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::Persistent<SVGStyleElement>& style) {
                        bindings::EventInit init;
                        Event* const event = Event::Create(u"error", init);
                        event->SetTrusted(true);
                        style->DispatchEvent(event);
                      },
                      cppgc::Persistent<SVGStyleElement>(this)));
}

}  // namespace mitto
