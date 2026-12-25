// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2007, 2008, 2011, 2012 Apple Inc. All rights reserved.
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
// the Free Software Foundation, Inc., 59 Temple Place - Suite 330,
// Boston, MA 02111-1307, USA.
//
// The DOM's DOMTokenList: the ordered set of tokens in an element's content
// attribute, such as classList's of `class`, which reads the attribute each
// time and writes it back serialized. One that a Known Gap makes, such as
// relList while its element has no class, has no element, and so no tokens,
// and keeps nothing.
//
// Upstream: third_party/blink/renderer/core/dom/dom_token_list.h
// Upstream: third_party/blink/renderer/core/dom/dom_token_list.cc
// Upstream: third_party/blink/renderer/core/dom/space_split_string.cc

#ifndef MITTO_DOM_DOM_TOKEN_LIST_H_
#define MITTO_DOM_DOM_TOKEN_LIST_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Element;

class DOMTokenList : public bindings::ScriptWrappable {
 public:
  // The tokens that supports() takes, as Blink's subclasses of DOMTokenList
  // validate them: none, those of RelList for the element's name, those of
  // HTMLIFrameElementSandbox, BlockingAttribute's "render", and those of
  // FocusgroupDOMTokenList.
  enum class SupportedTokens { kNone, kRel, kSandbox, kBlocking, kFocusgroup };

  // The list of `element`'s content attribute `attribute_name`, of no
  // namespace.
  static DOMTokenList* Create(
      Element& element,
      std::u16string attribute_name,
      SupportedTokens supported_tokens = SupportedTokens::kNone);
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  DOMTokenList(Element* element,
               std::u16string attribute_name,
               SupportedTokens supported_tokens = SupportedTokens::kNone);
  ~DOMTokenList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint32_t Length() const;
  std::optional<std::u16string> Item(uint32_t index) const;
  bool Contains(const std::u16string& token) const;
  void Add(const std::vector<std::u16string>& tokens,
           bindings::ExceptionState& exception_state);
  void Remove(const std::vector<std::u16string>& tokens,
              bindings::ExceptionState& exception_state);
  bool Toggle(const std::u16string& token,
              std::optional<bool> force,
              bindings::ExceptionState& exception_state);
  bool Replace(const std::u16string& token,
               const std::u16string& new_token,
               bindings::ExceptionState& exception_state);
  bool Supports(const std::u16string& token,
                bindings::ExceptionState& exception_state);
  std::u16string Value() const;
  void SetValue(const std::u16string& value);

  // The content attribute that the list reads and writes.
  const std::u16string& AttributeName() const { return attribute_name_; }

 protected:
  // The DOM standard's validation steps, Blink's ValidateTokenValue(), for a
  // token in lower case: a list with no supported tokens throws.
  virtual bool ValidateTokenValue(
      const std::u16string& token,
      bindings::ExceptionState& exception_state) const;

  Element* GetElement() const { return element_.Get(); }

 private:
  // The token set: the attribute's value split at HTML spaces, each token
  // once, in order.
  std::vector<std::u16string> Tokens() const;
  // The DOM standard's update steps: the set serialized into the attribute.
  void Update(const std::vector<std::u16string>& tokens);

  const cppgc::Member<Element> element_;
  const std::u16string attribute_name_;
  const SupportedTokens supported_tokens_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_TOKEN_LIST_H_
