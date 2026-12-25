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

#include "mitto/dom/dom_token_list.h"

#include <algorithm>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_dom_token_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/focusgroup.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_parser_idioms.h"

namespace mitto {

namespace {

// Blink's RelList: the link types of a link, and those of a, area and form,
// which SVG's and MathML's a share.
constexpr std::u16string_view kLinkRelTokens[] = {
    u"preload",
    u"preconnect",
    u"dns-prefetch",
    u"stylesheet",
    u"icon",
    u"alternate",
    u"prefetch",
    u"prerender",
    u"next",
    u"manifest",
    u"apple-touch-icon",
    u"apple-touch-icon-precomposed",
    u"canonical",
    u"modulepreload",
    u"allowed-alt-sxg",
    u"compression-dictionary",
};
constexpr std::u16string_view kHyperlinkRelTokens[] = {u"noreferrer",
                                                       u"noopener", u"opener"};

// Blink's kSupportedSandboxTokens.
constexpr std::u16string_view kSandboxTokens[] = {
    u"allow-downloads",
    u"allow-forms",
    u"allow-modals",
    u"allow-orientation-lock",
    u"allow-pointer-lock",
    u"allow-popups",
    u"allow-popups-to-escape-sandbox",
    u"allow-presentation",
    u"allow-same-origin",
    u"allow-same-site-none-cookies",
    u"allow-scripts",
    u"allow-storage-access-by-user-activation",
    u"allow-top-navigation",
    u"allow-top-navigation-by-user-activation",
};

// Blink's RelList::ValidateTokenValue().
bool IsSupportedRelToken(const Element& element, std::u16string_view token) {
  if (element.HasHTMLTagName(u"link")) {
    return std::ranges::contains(kLinkRelTokens, token);
  }
  const QualifiedName& name = element.TagQName();
  const bool is_hyperlink =
      element.HasHTMLTagName(u"a") || element.HasHTMLTagName(u"area") ||
      element.HasHTMLTagName(u"form") ||
      (name.local_name == u"a" &&
       (name.namespace_uri == html_names::kSvgNamespace ||
        name.namespace_uri == html_names::kMathMlNamespace));
  return is_hyperlink && std::ranges::contains(kHyperlinkRelTokens, token);
}

bool CheckEmptyToken(const std::u16string& token,
                     bindings::ExceptionState& exception_state) {
  if (!token.empty()) {
    return true;
  }
  exception_state.ThrowDOMException("SyntaxError",
                                    "The token provided must not be empty.");
  return false;
}

bool CheckTokenWithWhitespace(const std::u16string& token,
                              bindings::ExceptionState& exception_state) {
  if (std::none_of(token.begin(), token.end(), IsHTMLSpace)) {
    return true;
  }
  exception_state.ThrowDOMException(
      "InvalidCharacterError",
      base::StrCat({"The token provided ('", base::UTF16ToUTF8(token),
                    "') contains HTML space characters, which are not valid "
                    "in tokens."}));
  return false;
}

bool CheckTokenSyntax(const std::u16string& token,
                      bindings::ExceptionState& exception_state) {
  return CheckEmptyToken(token, exception_state) &&
         CheckTokenWithWhitespace(token, exception_state);
}

bool CheckTokensSyntax(const std::vector<std::u16string>& tokens,
                       bindings::ExceptionState& exception_state) {
  return std::all_of(tokens.begin(), tokens.end(),
                     [&exception_state](const std::u16string& token) {
                       return CheckTokenSyntax(token, exception_state);
                     });
}

bool Has(const std::vector<std::u16string>& tokens,
         const std::u16string& token) {
  return std::find(tokens.begin(), tokens.end(), token) != tokens.end();
}

}  // namespace

// static
DOMTokenList* DOMTokenList::Create(Element& element,
                                   std::u16string attribute_name,
                                   SupportedTokens supported_tokens) {
  return bindings::MakeGarbageCollected<DOMTokenList>(
      &element, std::move(attribute_name), supported_tokens);
}

// static
bindings::ScriptWrappable* DOMTokenList::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMTokenList>(
      info, bindings::V8DOMTokenList::kWrapperTypeInfo, nullptr,
      std::u16string());
}

DOMTokenList::DOMTokenList(Element* element,
                           std::u16string attribute_name,
                           SupportedTokens supported_tokens)
    : element_(element),
      attribute_name_(std::move(attribute_name)),
      supported_tokens_(supported_tokens) {}

DOMTokenList::~DOMTokenList() = default;

const bindings::WrapperTypeInfo* DOMTokenList::GetWrapperTypeInfo() const {
  return &bindings::V8DOMTokenList::kWrapperTypeInfo;
}

void DOMTokenList::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(element_);
}

std::vector<std::u16string> DOMTokenList::Tokens() const {
  std::vector<std::u16string> tokens;
  const std::u16string* value =
      element_ ? element_->FindAttribute(attribute_name_) : nullptr;
  if (!value) {
    return tokens;
  }
  size_t start = 0;
  while (start < value->size()) {
    while (start < value->size() && IsHTMLSpace((*value)[start])) {
      ++start;
    }
    size_t end = start;
    while (end < value->size() && !IsHTMLSpace((*value)[end])) {
      ++end;
    }
    if (end > start) {
      std::u16string token = value->substr(start, end - start);
      if (!Has(tokens, token)) {
        tokens.push_back(std::move(token));
      }
    }
    start = end;
  }
  return tokens;
}

void DOMTokenList::Update(const std::vector<std::u16string>& tokens) {
  // Blink's SpaceSplitString::SerializeToString().
  SetValue(base::JoinString(tokens, u" "));
}

uint32_t DOMTokenList::Length() const {
  return static_cast<uint32_t>(Tokens().size());
}

std::optional<std::u16string> DOMTokenList::Item(uint32_t index) const {
  const std::vector<std::u16string> tokens = Tokens();
  if (index >= tokens.size()) {
    return std::nullopt;
  }
  return tokens[index];
}

bool DOMTokenList::Contains(const std::u16string& token) const {
  return Has(Tokens(), token);
}

void DOMTokenList::Add(const std::vector<std::u16string>& tokens,
                       bindings::ExceptionState& exception_state) {
  if (!CheckTokensSyntax(tokens, exception_state)) {
    return;
  }
  std::vector<std::u16string> set = Tokens();
  for (const std::u16string& token : tokens) {
    if (!Has(set, token)) {
      set.push_back(token);
    }
  }
  Update(set);
}

void DOMTokenList::Remove(const std::vector<std::u16string>& tokens,
                          bindings::ExceptionState& exception_state) {
  if (!CheckTokensSyntax(tokens, exception_state)) {
    return;
  }
  // As Blink, which leaves a missing attribute missing.
  if (!element_ || !element_->FindAttribute(attribute_name_)) {
    return;
  }
  std::vector<std::u16string> set = Tokens();
  std::erase_if(set, [&tokens](const std::u16string& token) {
    return Has(tokens, token);
  });
  Update(set);
}

bool DOMTokenList::Toggle(const std::u16string& token,
                          std::optional<bool> force,
                          bindings::ExceptionState& exception_state) {
  if (!CheckTokenSyntax(token, exception_state)) {
    return false;
  }
  std::vector<std::u16string> set = Tokens();
  const bool present = Has(set, token);
  if (!force) {
    if (present) {
      std::erase(set, token);
    } else {
      set.push_back(token);
    }
    Update(set);
    return !present;
  }
  // Blink's SetTokenPresence(): the attribute changes only when the token's
  // presence does.
  if (*force != present) {
    if (*force) {
      set.push_back(token);
    } else {
      std::erase(set, token);
    }
    Update(set);
  }
  return *force;
}

bool DOMTokenList::Replace(const std::u16string& token,
                           const std::u16string& new_token,
                           bindings::ExceptionState& exception_state) {
  if (!CheckEmptyToken(token, exception_state) ||
      !CheckEmptyToken(new_token, exception_state) ||
      !CheckTokenWithWhitespace(token, exception_state) ||
      !CheckTokenWithWhitespace(new_token, exception_state)) {
    return false;
  }
  // The Infra Standard's replace in an ordered set, as Blink runs it.
  std::vector<std::u16string> set = Tokens();
  bool found_old_token = false;
  bool found_new_token = false;
  bool did_update = false;
  for (size_t i = 0; i < set.size(); ++i) {
    if (found_old_token) {
      if (set[i] == new_token) {
        set.erase(set.begin() + i);
        break;
      }
    } else if (found_new_token) {
      if (set[i] == token) {
        set.erase(set.begin() + i);
        did_update = true;
        break;
      }
    } else if (set[i] == token) {
      found_old_token = true;
      set[i] = new_token;
      did_update = true;
    } else if (set[i] == new_token) {
      found_new_token = true;
    }
  }
  if (!did_update) {
    return false;
  }
  Update(set);
  return true;
}

bool DOMTokenList::Supports(const std::u16string& token,
                            bindings::ExceptionState& exception_state) {
  return ValidateTokenValue(base::ToLowerASCII(token), exception_state);
}

bool DOMTokenList::ValidateTokenValue(
    const std::u16string& token,
    bindings::ExceptionState& exception_state) const {
  switch (supported_tokens_) {
    case SupportedTokens::kNone:
      exception_state.ThrowTypeError("DOMTokenList has no supported tokens.");
      return false;
    case SupportedTokens::kRel:
      return IsSupportedRelToken(*element_, token);
    case SupportedTokens::kSandbox:
      return std::ranges::contains(kSandboxTokens, token);
    case SupportedTokens::kBlocking:
      return token == u"render";
    case SupportedTokens::kFocusgroup:
      return focusgroup::IsValidFocusgroupToken(token);
  }
}

std::u16string DOMTokenList::Value() const {
  const std::u16string* value =
      element_ ? element_->FindAttribute(attribute_name_) : nullptr;
  return value ? *value : std::u16string();
}

void DOMTokenList::SetValue(const std::u16string& value) {
  if (element_) {
    element_->SetAttributeWithoutValidation(attribute_name_, value);
  }
}

}  // namespace mitto
