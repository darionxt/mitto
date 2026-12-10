// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/xml_http_request_upload.h"

#include "mitto/bindings/v8_xml_http_request_upload.h"
#include "mitto/dom/progress_event.h"
#include "mitto/dom/xml_http_request.h"

namespace mitto {

XMLHttpRequestUpload::XMLHttpRequestUpload(XMLHttpRequest* xml_http_request)
    : xml_http_request_(xml_http_request) {}

XMLHttpRequestUpload::~XMLHttpRequestUpload() = default;

const bindings::WrapperTypeInfo* XMLHttpRequestUpload::GetWrapperTypeInfo()
    const {
  return &bindings::V8XMLHttpRequestUpload::kWrapperTypeInfo;
}

void XMLHttpRequestUpload::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(xml_http_request_);
  XMLHttpRequestEventTarget::Trace(visitor);
}

void XMLHttpRequestUpload::DispatchLoadStart(uint64_t total) {
  Dispatch(u"loadstart", true, 0, total);
}

void XMLHttpRequestUpload::DispatchProgressEvent(
    uint64_t bytes_sent,
    uint64_t total_bytes_to_be_sent) {
  last_bytes_sent_ = bytes_sent;
  last_total_bytes_to_be_sent_ = total_bytes_to_be_sent;
  Dispatch(u"progress", true, bytes_sent, total_bytes_to_be_sent);
}

void XMLHttpRequestUpload::DispatchEventAndLoadEnd(const std::u16string& type,
                                                   bool length_computable,
                                                   uint64_t bytes_sent,
                                                   uint64_t total) {
  Dispatch(type, length_computable, bytes_sent, total);
  Dispatch(u"loadend", length_computable, bytes_sent, total);
}

void XMLHttpRequestUpload::Dispatch(const std::u16string& type,
                                    bool length_computable,
                                    uint64_t bytes_sent,
                                    uint64_t total) {
  if (xml_http_request_->CanDispatch()) {
    DispatchEvent(ProgressEvent::CreateTrusted(type, length_computable,
                                               bytes_sent, total));
  }
}

void XMLHttpRequestUpload::HandleRequestError(const std::u16string& type) {
  const bool length_computable =
      last_total_bytes_to_be_sent_ > 0 &&
      last_bytes_sent_ <= last_total_bytes_to_be_sent_;
  DispatchEventAndLoadEnd(type, length_computable, last_bytes_sent_,
                          last_total_bytes_to_be_sent_);
}

}  // namespace mitto
