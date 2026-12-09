// Copyright (C) 2008, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2012 Motorola Mobility Inc.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// The HTML Standard's Location, the window's location, which its document's
// location gives too: the parts of the URL of the window's document, read as
// Blink's Location reads them, and the navigations that its setters,
// assign(), replace() and reload() start, as Blink's start them
// (frame_loader.h), and the origins of its frame's ancestors.
//
// A caller that may not access its window reaches only its [CrossOrigin]
// members, the href setter and replace(), as the Location exotic object gives
// them (cross_origin_properties.h), and gets its window's SecurityError for
// any other property.
//
// Upstream: third_party/blink/renderer/core/frame/location.cc
// Upstream: third_party/blink/renderer/core/url/url_utils_read_only.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/binding_security.cc

#ifndef MITTO_DOM_LOCATION_H_
#define MITTO_DOM_LOCATION_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/frame_loader.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

class GURL;

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class DOMStringList;
class Window;

class Location final : public bindings::ScriptWrappable {
 public:
  static Location* Create(Window* window);
  // A Location of no window, whose URL is about:blank's, for a Known Gap that
  // gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  // bind_gen's AccessCheckCallback() of Location: whether `accessing_context`
  // may access the Location that `accessed_object` wraps, which
  // BindingSecurity::ShouldAllowAccessTo() asks of its window, as
  // Window::AccessCheckCallback() asks of a window. V8 asks for a caller whose
  // context's security token is not that of the Location's realm, its
  // window's.
  static bool AccessCheckCallback(v8::Local<v8::Context> accessing_context,
                                  v8::Local<v8::Object> accessed_object,
                                  v8::Local<v8::Value> data);
  // BindingSecurity::FailedAccessCheckFor() of a Location: the SecurityError of
  // its window (Window::FailedAccessCheckFor()).
  static void FailedAccessCheckFor(v8::Isolate* isolate,
                                   v8::Local<v8::Object> holder);

  explicit Location(Window* window);
  ~Location() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Href() const;
  void SetHref(const std::u16string& value,
               bindings::ExceptionState& exception_state);
  std::u16string Origin() const;
  std::u16string Protocol() const;
  void SetProtocol(const std::u16string& value,
                   bindings::ExceptionState& exception_state);
  std::u16string Host() const;
  void SetHost(const std::u16string& value,
               bindings::ExceptionState& exception_state);
  std::u16string Hostname() const;
  void SetHostname(const std::u16string& value,
                   bindings::ExceptionState& exception_state);
  std::u16string Port() const;
  void SetPort(const std::u16string& value,
               bindings::ExceptionState& exception_state);
  std::u16string Pathname() const;
  void SetPathname(const std::u16string& value,
                   bindings::ExceptionState& exception_state);
  std::u16string Search() const;
  void SetSearch(const std::u16string& value,
                 bindings::ExceptionState& exception_state);
  std::u16string Hash() const;
  void SetHash(const std::u16string& value,
               bindings::ExceptionState& exception_state);
  void Assign(const std::u16string& url,
              bindings::ExceptionState& exception_state);
  void Replace(const std::u16string& url,
               bindings::ExceptionState& exception_state);
  void Reload();
  DOMStringList* AncestorOrigins();
  std::u16string ToString() const;

 private:
  GURL Url() const;
  // Location::SetLocation(): `url` resolved against the entered window's
  // document, which throws a SyntaxError if it does not resolve, then the
  // window's frame navigates there.
  void SetLocation(const std::u16string& url,
                   bindings::ExceptionState& exception_state,
                   FrameLoadType type = FrameLoadType::kStandard);

  cppgc::Member<Window> window_;
  // What ancestorOrigins gave first, which it keeps for the document, as
  // AncestorOriginsStoredOnDocument has it.
  cppgc::Member<DOMStringList> ancestor_origins_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LOCATION_H_
