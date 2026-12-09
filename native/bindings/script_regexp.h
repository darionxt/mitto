// Copyright (C) 2004, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2008 Collabora Ltd.
// Copyright (C) 2011 Peter Varga (pvarga@webkit.org), University of Szeged
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2003, 2008, 2009 Apple Inc. All rights reserved.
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
// A regular expression that the DOM itself matches, such as an input's
// pattern attribute, as Blink's ScriptRegexp has it: compiled and run in a
// context of its own, which the isolate makes the first time one is used
// (PerIsolateData::EnsureScriptRegexpContext()), so that nothing a page does
// to its RegExp reaches it and its matches leave the page's RegExp.$1 and
// the like alone, with Blink's limit on backtracking.
//
// Upstream: third_party/blink/renderer/platform/bindings/script_regexp.h
// Upstream: third_party/blink/renderer/platform/bindings/script_regexp.cc

#ifndef MITTO_BINDINGS_SCRIPT_REGEXP_H_
#define MITTO_BINDINGS_SCRIPT_REGEXP_H_

#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-regexp.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto::bindings {

enum class TextCaseSensitivity { kTextCaseSensitive, kTextCaseInsensitive };
enum class MultilineMode { kMultilineDisabled, kMultilineEnabled };
// Map to, respectively: neither u nor v flags, u flag, v flag.
enum class UnicodeMode { kBmpOnly, kUnicode, kUnicodeSets };

class ScriptRegexp final : public cppgc::GarbageCollected<ScriptRegexp> {
 public:
  // For TextCaseSensitivity argument, kTextCaseInsensitive just adds "i"
  // flag, which is not ASCII case-insensitive match.
  ScriptRegexp(v8::Isolate* isolate,
               std::u16string_view pattern,
               TextCaseSensitivity case_sensitivity,
               MultilineMode multiline_mode = MultilineMode::kMultilineDisabled,
               UnicodeMode unicode_mode = UnicodeMode::kBmpOnly);

  ScriptRegexp(const ScriptRegexp&) = delete;
  ScriptRegexp& operator=(const ScriptRegexp&) = delete;
  ~ScriptRegexp();

  // Attempt to match the given input string against the regexp. Returns the
  // index of the match within the input string on success and -1 otherwise.
  // If `match_length` is provided, then it is populated with the length of
  // the match on success.
  int Match(std::u16string_view string,
            int start_from = 0,
            int* match_length = nullptr) const;

  bool IsValid() const { return !regex_.IsEmpty(); }
  // ExceptionMessage() is available only if !IsValid().
  const std::u16string& ExceptionMessage() const { return exception_message_; }

  void Trace(cppgc::Visitor* visitor) const;

 private:
  const raw_ptr<v8::Isolate> isolate_;
  v8::TracedReference<v8::RegExp> regex_;
  std::u16string exception_message_;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_SCRIPT_REGEXP_H_
