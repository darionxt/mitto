// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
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
// The event handler content attributes of elements, such as onclick, as
// Blink's JSEventHandlerForContentAttribute and the attribute tables of its
// elements have them: setting one gives the element, or for some of a body's
// and a frameset's its window, a handler that is compiled from the
// attribute's text the first time it is needed, with the element, its form
// owner and its document as scopes.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/js_event_handler_for_content_attribute.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_body_element.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_set_element.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc

#ifndef MITTO_DOM_EVENT_HANDLER_ATTRIBUTES_H_
#define MITTO_DOM_EVENT_HANDLER_ATTRIBUTES_H_

#include <string>
#include <string_view>

#include "mitto/dom/markup_position.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class Element;
class EventTarget;
struct QualifiedName;

// The HTML Standard's internal raw uncompiled handler: what an event handler
// content attribute set, until it is compiled.
class RawEventHandler final : public cppgc::GarbageCollected<RawEventHandler> {
 public:
  // The text of the attribute `function_name`, from the document at
  // `source_url`, where it was at `position`. `on_error` for an onerror
  // attribute, whose handler on a window takes the five arguments of the
  // special error event handling.
  RawEventHandler(std::u16string function_name,
                  std::u16string body,
                  std::u16string source_url,
                  MarkupPosition position,
                  bool on_error);
  ~RawEventHandler();

  void Trace(cppgc::Visitor* visitor) const {}

  // Whether it has been compiled, or has failed to.
  bool did_compile() const { return did_compile_; }
  // The attribute's text, Blink's ScriptBody().
  const std::u16string& body() const { return body_; }

  // Compiles it for `target`, the element or window whose handler it is, the
  // first time it is needed: the function, or null if the target's document
  // has no window or the text does not parse as a function body, which is
  // reported as an uncaught error.
  v8::Local<v8::Value> Compile(v8::Isolate* isolate, EventTarget& target);

 private:
  const std::u16string function_name_;
  const std::u16string body_;
  const std::u16string source_url_;
  const MarkupPosition position_;
  const bool on_error_;
  bool did_compile_ = false;
};

// The event type that the content attribute `name` of an HTML, SVG or MathML
// element sets a handler for, as Blink's
// HTMLElement::EventNameForAttributeName() gives it, or empty for one that is
// not an event handler content attribute.
std::u16string_view EventNameForAttributeName(const QualifiedName& name);

// The event type of the window's handler that the content attribute `name` of
// a body or a frameset element sets, or empty.
std::u16string_view BodyWindowEventNameForAttributeName(
    const QualifiedName& name);
std::u16string_view FrameSetWindowEventNameForAttributeName(
    const QualifiedName& name);

// Blink's Element::SetElementAttributeEventListenerFromScriptBody() and
// SetWindowAttributeEventListenerFromScriptBody(): the handler for
// `event_type` of `element`, or of its document's window, from the attribute
// `name` that changed to `value`, which a null value removes. The window's
// policies check the text of a handler that a page or the parser sets, as
// Blink's ShouldBlockInlineScriptAttributeSet() does with
// CheckCSPOnInlineScriptAttributeSet on, and one that they refuse leaves the
// handler that was there.
void SetElementAttributeEventListenerFromScriptBody(
    Element& element,
    std::u16string_view event_type,
    const QualifiedName& name,
    const std::u16string* value);
void SetWindowAttributeEventListenerFromScriptBody(
    Element& element,
    std::u16string_view event_type,
    const QualifiedName& name,
    const std::u16string* value);

// While one lives, the handlers set are a copy's, as Blink's kByCloning
// reason marks them, which the policies do not check as they are set.
class CloningAttributesScope {
 public:
  CloningAttributesScope();
  CloningAttributesScope(const CloningAttributesScope&) = delete;
  CloningAttributesScope& operator=(const CloningAttributesScope&) = delete;
  ~CloningAttributesScope();
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_HANDLER_ATTRIBUTES_H_
