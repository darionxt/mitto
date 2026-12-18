// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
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
// Copyright (C) 2007-2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What CSSStyleDeclaration's objects share: the declarations that a page reads
// and writes by a property's name, such as "border-top", or as a member,
// borderTop.
//
// A rule's and an element's are in property_set_css_style_declaration.h, and
// getComputedStyle()'s in css_computed_style_declaration.h.
//
// Upstream: third_party/blink/renderer/core/css/css_style_declaration.h
// Upstream: third_party/blink/renderer/core/css/css_style_declaration.cc

#ifndef MITTO_DOM_CSS_STYLE_DECLARATION_H_
#define MITTO_DOM_CSS_STYLE_DECLARATION_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSRule;

// https://drafts.csswg.org/cssom/#the-cssstyledeclaration-interface
class CSSStyleDeclaration : public bindings::ScriptWrappable {
 public:
  // Declarations of no rule, none at first, for the `style` of a rule that has
  // no class yet.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  ~CSSStyleDeclaration() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. A property that the declarations do not set,
  // or a name that is no property's, has the value "".
  virtual std::u16string CssText() const = 0;
  virtual void SetCssText(const std::u16string& text,
                          bindings::ExceptionState& exception_state) = 0;
  virtual uint32_t Length() const = 0;
  virtual std::u16string Item(uint32_t index) const = 0;
  virtual std::u16string GetPropertyValue(const std::u16string& name) const = 0;
  virtual std::u16string GetPropertyPriority(
      const std::u16string& name) const = 0;
  virtual void SetProperty(const std::u16string& name,
                           const std::u16string& value,
                           const std::u16string& priority,
                           bindings::ExceptionState& exception_state) = 0;
  virtual std::u16string RemoveProperty(
      const std::u16string& name,
      bindings::ExceptionState& exception_state) = 0;
  virtual CSSRule* ParentRule() const;
  std::u16string CssFloat() const;
  void SetCssFloat(const std::u16string& value,
                   bindings::ExceptionState& exception_state);

  // The named properties, which are the properties and aliases that a page
  // has, whether or not they are set. A property takes any value, which is
  // converted only for a name that is one's, and a name that is none's is left
  // to an ordinary property of the object.
  std::optional<std::u16string> AnonymousNamedGetter(
      const std::u16string& name) const;
  bool AnonymousNamedSetter(const std::u16string& name,
                            v8::Local<v8::Value> value);
  // As in Blink, every property counts as deleted, since a page can have
  // defined one of the same name itself.
  bool AnonymousNamedDeleter(const std::u16string& name) { return true; }
  std::vector<std::u16string> NamedPropertyEnumerator() const;
  bool NamedPropertyQuery(const std::u16string& name) const;

 protected:
  CSSStyleDeclaration();

  // The value of a property that is no alias and no custom property.
  virtual std::u16string ValueOf(CssPropertyId property) const = 0;
  // Sets a property, which can be an alias, or kVariable for the custom
  // property `custom_property_name`.
  virtual void SetValue(CssPropertyId unresolved_property,
                        std::u16string_view custom_property_name,
                        std::u16string_view value,
                        bool important,
                        bindings::ExceptionState& exception_state) = 0;
  // Sets a property that takes a number as it is, and returns whether it did.
  virtual bool SetNumber(CssPropertyId unresolved_property, double value);
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_STYLE_DECLARATION_H_
