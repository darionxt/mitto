// Copyright (C) 2003, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2006 Apple Computer, Inc.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
// MA 02110-1301 USA
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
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

#include "mitto/dom/dom_parser.h"

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/bindings/v8_dom_parser.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/html_document.h"
#include "mitto/dom/sanitizer.h"
#include "mitto/dom/trusted_html_parser_options.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/dom/xml_document.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// static
DOMParser* DOMParser::Create() {
  return bindings::MakeGarbageCollected<DOMParser>(Window::Current());
}

DOMParser::DOMParser(Window& window) : window_(&window) {}

DOMParser::~DOMParser() = default;

const bindings::WrapperTypeInfo* DOMParser::GetWrapperTypeInfo() const {
  return &bindings::V8DOMParser::kWrapperTypeInfo;
}

void DOMParser::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  bindings::ScriptWrappable::Trace(visitor);
}

Document* DOMParser::ParseFromString(
    const bindings::TrustedString& trusted_string,
    const std::u16string& type,
    bindings::ExceptionState& exception_state) {
  std::u16string compliant_string;
  const std::u16string& string = TrustedTypesCheckForHTML(
      trusted_string, window_.Get(), "DOMParser", "parseFromString",
      compliant_string, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  // DocumentInit with the window's URL and the window as its execution
  // context, which gives the window's origin, and no frame: an HTML document,
  // or an XML document whose MIME type is the one given, which the parser
  // that the runtime-enabled features pick reads (document_parser.h).
  Document* document = nullptr;
  if (type == u"text/html") {
    document = HTMLDocument::Create();
  } else {
    document = XMLDocument::Create(type);
  }
  document->SetCreator(window_);
  const Document& creator = window_->GetDocument();
  document->SetUrl(creator.UrlForBinding());
  document->SetOrigin(creator.GetOrigin());
  document->SetAllowDeclarativeShadowRoots(false);
  document->SetContent(string);
  return document;
}

namespace {

// The execution context of the current realm, which a static method that
// Blink calls [CallWith=ExecutionContext] takes.
ExecutionContext* CurrentContext(bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  return ExecutionContext::From(isolate, isolate->GetCurrentContext());
}

// Blink's Document::parseHTMLInternal(), beside DOMParser's, which it
// follows: with no URL, so at about:blank, and the current window as its
// execution context, which gives that window's origin, and no frame.
Document* ParseHTMLInternal(
    const std::u16string& html,
    const std::optional<StreamingSanitizer>& sanitizer) {
  Window& window = Window::Current();
  Document* const document = HTMLDocument::Create();
  document->SetCreator(&window);
  document->SetOrigin(window.GetDocument().GetOrigin());
  document->SetAllowDeclarativeShadowRoots(true);
  document->SetContent(html, sanitizer ? &*sanitizer : nullptr);
  return document;
}

// Blink's parseHTMLUnsafe() and parseHTML(): the document of `html`, with the
// sanitizer that `options` give in `mode`, if any. Nothing once that threw.
Document* ParseHTMLWithOptions(const std::u16string& html,
                               SanitizerConfiguration::Mode mode,
                               const HtmlSettingOptions& options,
                               bindings::ExceptionState& exception_state) {
  const std::optional<StreamingSanitizer> sanitizer =
      CreateStreamingSanitizer(mode, options, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return ParseHTMLInternal(html, sanitizer);
}

}  // namespace

Document* Document::ParseHTMLUnsafe(const bindings::TrustedString& trusted_html,
                                    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, CurrentContext(exception_state),
      "Document", "parseHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  // Options that a default policy's createParserOptions() vetted take effect.
  if (resolved_options.trusted) {
    return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kUnsafe,
                                resolved_options, exception_state);
  }
  return ParseHTMLInternal(html, std::nullopt);
}

Document* Document::ParseHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::ParseHTMLUnsafeOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, CurrentContext(exception_state),
      "Document", "parseHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kUnsafe,
                              resolved_options, exception_state);
}

Document* Document::ParseHTMLUnsafe(const bindings::TrustedString& trusted_html,
                                    TrustedHTMLParserOptions* options,
                                    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(*options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, CurrentContext(exception_state),
      "Document", "parseHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kUnsafe,
                              resolved_options, exception_state);
}

Document* Document::ParseHTML(const std::u16string& html,
                              const bindings::SetHTMLOptions& options,
                              bindings::ExceptionState& exception_state) {
  return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kSafe,
                              HtmlSettingOptions(options), exception_state);
}

}  // namespace mitto
