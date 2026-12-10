// Copyright (C) 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// What a ScriptLoader needs of a script element, the HTML Standard's or SVG's,
// as Blink's ScriptElementBase has it: the values of the attributes that
// prepare the script, the events it fires, and where its text starts.
//
// Upstream: third_party/blink/renderer/core/script/script_element_base.h

#ifndef MITTO_DOM_SCRIPT_ELEMENT_BASE_H_
#define MITTO_DOM_SCRIPT_ELEMENT_BASE_H_

#include <optional>
#include <string>
#include <string_view>

namespace mitto {

class Element;
class ScriptLoader;

class ScriptElementBase {
 public:
  virtual Element& AsElement() = 0;
  virtual const Element& AsElement() const = 0;
  virtual ScriptLoader& Loader() const = 0;

  // The attributes, null for one that is missing, and those that SVG's
  // script element lacks, such as async, missing there.
  virtual std::optional<std::u16string> SourceAttributeValue() const = 0;
  virtual std::optional<std::u16string> TypeAttributeValue() const = 0;
  virtual std::optional<std::u16string> LanguageAttributeValue() const = 0;
  virtual std::optional<std::u16string> EventAttributeValue() const = 0;
  virtual std::optional<std::u16string> ForAttributeValue() const = 0;
  virtual std::optional<std::u16string> CharsetAttributeValue() const = 0;
  virtual std::optional<std::u16string> IntegrityAttributeValue() const = 0;
  virtual std::optional<std::u16string> CrossOriginAttributeValue() const = 0;
  virtual std::optional<std::u16string> ReferrerPolicyAttributeValue()
      const = 0;
  virtual std::optional<std::u16string> FetchPriorityAttributeValue() const = 0;
  virtual bool AsyncAttributeValue() const = 0;
  virtual bool DeferAttributeValue() const = 0;
  virtual bool NomoduleAttributeValue() const = 0;

  // https://html.spec.whatwg.org/C/#potentially-render-blocking
  virtual bool IsPotentiallyRenderBlocking() const = 0;

  // Where the script's text starts in its document, a zero-based line and
  // column, as Blink's TextPosition: the offsets of an inline script's
  // errors.
  virtual int StartLine() const = 0;
  virtual int StartColumn() const = 0;

  // Fire load and error at the element, which do not bubble.
  virtual void DispatchLoadEvent() = 0;
  virtual void DispatchErrorEvent() = 0;

  // Whether `child_text`, the children's text, is Trusted Types'
  // [[ScriptText]], as Blink's ScriptTextInternalSlot() keeps it: the empty
  // string of a new element, the text that the parser gave it at its end
  // tag, unless something else changed its children first, or that a setter
  // gave it, a TrustedScript's wherever a policy requires one. The element
  // keeps the slot whether or not a policy requires Trusted Types yet, and
  // compares the text, as Blink does, so that a change of the children that
  // keeps the text passes a policy that comes later.
  virtual bool ChildTextIsScriptText(
      const std::u16string& child_text) const = 0;
  // Lets the slot go once the script has started, after which nothing reads
  // it.
  virtual void ReleaseScriptText() = 0;
  // The interface's name, "HTMLScriptElement" or "SVGScriptElement", as
  // Blink's GetElementName() gives it for that check's sink.
  virtual std::string_view InterfaceName() const = 0;

 protected:
  ~ScriptElementBase() = default;
};

// The script element that `element` is, Blink's ScriptLoaderFromElement(), or
// null for any other element.
ScriptElementBase* ToScriptElement(Element& element);

}  // namespace mitto

#endif  // MITTO_DOM_SCRIPT_ELEMENT_BASE_H_
