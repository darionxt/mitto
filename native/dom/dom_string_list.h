// Copyright (C) 2010 Google Inc. All Rights Reserved.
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
//
// The HTML Standard's DOMStringList, a list of strings that a page reads by
// index: IndexedDB's lists of object store and index names, and a window's
// location.ancestorOrigins.
//
// Upstream: third_party/blink/renderer/core/dom/dom_string_list.h
// Upstream: third_party/blink/renderer/core/dom/dom_string_list.cc

#ifndef MITTO_DOM_DOM_STRING_LIST_H_
#define MITTO_DOM_DOM_STRING_LIST_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class DOMStringList final : public bindings::ScriptWrappable {
 public:
  explicit DOMStringList(std::vector<std::u16string> strings = {});
  ~DOMStringList() override;

  // An empty list, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  uint32_t Length() const { return static_cast<uint32_t>(strings_.size()); }
  // Null past the end.
  std::optional<std::u16string> Item(uint32_t index) const;
  bool Contains(const std::u16string& string) const;

  // What Blink's IndexedDB uses to fill one.
  void Append(const std::u16string& string) { strings_.push_back(string); }
  // Sorts the strings by their code units.
  void Sort();

 private:
  std::vector<std::u16string> strings_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_STRING_LIST_H_
