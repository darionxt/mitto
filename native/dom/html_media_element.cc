// Copyright (C) 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All rights
// reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_media_element.h"

#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_media_element.h"
#include "mitto/dom/execution_context.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/type_checks.h"

namespace mitto {

HTMLMediaElement::HTMLMediaElement(Document& document,
                                   const std::u16string& local_name)
    : HTMLElement(document, local_name) {}

const bindings::WrapperTypeInfo* HTMLMediaElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLMediaElement::kWrapperTypeInfo;
}

bool HTMLMediaElement::IsInteractiveContent() const {
  return FindAttribute(u"controls");
}

std::u16string HTMLMediaElement::Preload() const {
  const std::u16string* value = FindAttribute(u"preload");
  if (value && base::EqualsCaseInsensitiveASCII(*value, u"none")) {
    return u"none";
  }
  if (value && base::EqualsCaseInsensitiveASCII(*value, u"metadata")) {
    return u"metadata";
  }
  if (value &&
      (value->empty() || base::EqualsCaseInsensitiveASCII(*value, u"auto"))) {
    return u"auto";
  }
  return u"metadata";
}

void HTMLMediaElement::SetPreload(const std::u16string& value) {
  SetAttributeWithoutValidation(u"preload", value);
}

std::u16string HTMLMediaElement::CanPlayType(const std::u16string& type) const {
  switch (media::MediaElementSupportsType(
      type, media::PlatformDecoders::Of(ExecutionContext::Current().Start()))) {
    case media::SupportsType::kNotSupported:
      return u"";
    case media::SupportsType::kMaybeSupported:
      return u"maybe";
    case media::SupportsType::kSupported:
      return u"probably";
  }
}

Element::FocusableState HTMLMediaElement::SupportsFocus() const {
  // ShouldShowControls(): a document in which scripts run shows them by its
  // controls attribute. No document of a Page is a media document.
  if (FindAttribute(u"controls")) {
    return FocusableState::kFocusable;
  }
  return HTMLElement::SupportsFocus();
}

Element::FocusableState HTMLMediaElement::IsFocusableState() const {
  // No element of a Page is in full screen.
  return SupportsFocus();
}

int32_t HTMLMediaElement::DefaultTabIndex() const {
  return 0;
}

}  // namespace mitto
