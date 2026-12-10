// Copyright (C) 2003, 2006 Apple Computer, Inc.
// Copyright (C) 2003, 2006, 2008 Apple Inc. All rights reserved.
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
//
// DOM Parsing's DOMParser, as Blink's: parseFromString() makes a new document
// of the type it is given, at the URL and with the origin of the window that
// made the parser, with no window of its own, so its scripts never run and
// its parser's scripting flag is off.
//
// An HTML document is parsed as document.open(), write() and close() would
// parse it, with declarative shadow roots refused, and an XML document with
// the XML parser that the runtime-enabled features pick, as Blink's does.
//
// Upstream: third_party/blink/renderer/core/xml/dom_parser.h
// Upstream: third_party/blink/renderer/core/xml/dom_parser.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc

#ifndef MITTO_DOM_DOM_PARSER_H_
#define MITTO_DOM_DOM_PARSER_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/trusted_string.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;
class Window;

class DOMParser final : public bindings::ScriptWrappable {
 public:
  // A parser of the current window, as Blink's takes its ScriptState's.
  static DOMParser* Create();

  explicit DOMParser(Window& window);
  ~DOMParser() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. `type` is one of SupportedType's strings.
  Document* ParseFromString(const bindings::TrustedString& string,
                            const std::u16string& type,
                            bindings::ExceptionState& exception_state);

 private:
  const cppgc::Member<Window> window_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_PARSER_H_
