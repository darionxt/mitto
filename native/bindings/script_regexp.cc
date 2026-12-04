// Copyright (C) 2004, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2008 Collabora Ltd.
// Copyright (C) 2011 Peter Varga (pvarga@webkit.org), University of Szeged
// Copyright (C) 2013 Google Inc. All rights reserved.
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
//
// Upstream: third_party/blink/renderer/platform/bindings/script_regexp.cc

#include "mitto/bindings/script_regexp.h"

#include <stdint.h>

#include <limits>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-primitive.h"

namespace mitto::bindings {

namespace {
const uint32_t kBacktrackLimit = 1'000'000;
}  // namespace

ScriptRegexp::ScriptRegexp(v8::Isolate* isolate,
                           std::u16string_view pattern,
                           TextCaseSensitivity case_sensitivity,
                           MultilineMode multiline_mode,
                           UnicodeMode unicode_mode)
    : isolate_(isolate) {
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Context> context =
      PerIsolateData::From(isolate)->EnsureScriptRegexpContext();
  const v8::Context::Scope scope(context);
  const v8::TryCatch try_catch(isolate);

  unsigned flags = v8::RegExp::kNone;
  if (case_sensitivity != TextCaseSensitivity::kTextCaseSensitive) {
    flags |= v8::RegExp::kIgnoreCase;
  }
  if (multiline_mode == MultilineMode::kMultilineEnabled) {
    flags |= v8::RegExp::kMultiline;
  }
  if (unicode_mode == UnicodeMode::kUnicode) {
    flags |= v8::RegExp::kUnicode;
  } else if (unicode_mode == UnicodeMode::kUnicodeSets) {
    flags |= v8::RegExp::kUnicodeSets;
  }

  v8::Local<v8::RegExp> regex;
  if (v8::RegExp::NewWithBacktrackLimit(context, ToV8String(isolate, pattern),
                                        static_cast<v8::RegExp::Flags>(flags),
                                        kBacktrackLimit)
          .ToLocal(&regex)) {
    regex_.Reset(isolate, regex);
  }
  if (try_catch.HasCaught() && !try_catch.Message().IsEmpty()) {
    FromV8String(isolate, try_catch.Message()->Get(), &exception_message_);
  }
}

ScriptRegexp::~ScriptRegexp() = default;

int ScriptRegexp::Match(std::u16string_view string,
                        int start_from,
                        int* match_length) const {
  if (match_length) {
    *match_length = 0;
  }

  if (regex_.IsEmpty()) {
    return -1;
  }

  // v8 strings are limited to int.
  if (string.length() > static_cast<size_t>(std::numeric_limits<int>::max())) {
    return -1;
  }

  const v8::HandleScope handle_scope(isolate_);
  const v8::Local<v8::Context> context =
      PerIsolateData::From(isolate_)->EnsureScriptRegexpContext();
  const v8::Context::Scope scope(context);
  const v8::TryCatch try_catch(isolate_);

  const v8::Local<v8::RegExp> regex = regex_.Get(isolate_);
  const v8::Local<v8::String> subject =
      ToV8String(isolate_, string.substr(start_from));
  v8::Local<v8::Value> return_value;
  if (!regex->Exec(context, subject).ToLocal(&return_value)) {
    return -1;
  }

  // RegExp#exec returns null if there's no match, otherwise it returns an
  // Array of strings with the first being the whole match string and others
  // being subgroups. The Array also has some random properties tacked on like
  // "index" which is the offset of the match.
  //
  // https://developer.mozilla.org/en-US/docs/JavaScript/Reference/Global_Objects/RegExp/exec

  if (!return_value->IsArray()) {
    return -1;
  }

  const v8::Local<v8::Array> result = return_value.As<v8::Array>();
  v8::Local<v8::Value> match_offset;
  if (!result->Get(context, ToV8StringFromUtf8(isolate_, "index"))
           .ToLocal(&match_offset)) {
    return -1;
  }
  if (match_length) {
    v8::Local<v8::Value> match;
    if (!result->Get(context, 0).ToLocal(&match)) {
      return -1;
    }
    *match_length = match.As<v8::String>()->Length();
  }

  return match_offset.As<v8::Int32>()->Value() + start_from;
}

void ScriptRegexp::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(regex_);
}

}  // namespace mitto::bindings
