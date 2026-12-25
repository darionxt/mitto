// Copyright 2021 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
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
//
// The CSS Custom Highlight API's HighlightRegistry, CSS.highlights, as Blink's:
// one for each window, made the first time a page asks for it, which maps a
// name to a Highlight, in the order the names were set. Setting a name again
// replaces its Highlight in place. Each entry keeps the count of the setting
// that made it, which Chrome's painting reads to stack Highlights of one
// priority. Its iterators see the changes made while they run, as Blink's live
// iteration source does. highlightsFromPoint() hit-tests the layout and finds
// the Highlights of the text there as Blink's markers of them have it, which
// it works out at each call, as the hit test brings them up to date in Blink.
// The ranges of a text control's value are no node's here, so none is found.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.h
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry_map_entry.h
// Upstream: third_party/blink/renderer/core/editing/markers/document_marker_controller.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc
// Upstream: third_party/blink/renderer/core/dom/static_range.cc

#ifndef MITTO_DOM_HIGHLIGHT_REGISTRY_H_
#define MITTO_DOM_HIGHLIGHT_REGISTRY_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/live_collection_iterator.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class PairIterationSource;
struct HighlightsFromPointOptions;
}  // namespace bindings

class Highlight;
class Window;

class HighlightRegistry final : public bindings::ScriptWrappable {
 public:
  // The registry of `window`, which it makes the first time, as Blink's
  // HighlightRegistry::From() makes the window's supplement.
  static HighlightRegistry* From(Window& window);

  explicit HighlightRegistry(Window& window);
  ~HighlightRegistry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: its maplike's and highlightsFromPoint(),
  // which gives HighlightHitResults, the topmost Highlight first.
  size_t size() const { return entries_.size(); }
  bool GetMapEntry(const std::u16string& key, Highlight*& value) const;
  bool Has(const std::u16string& key) const;
  void SetForBinding(const std::u16string& key,
                     Highlight* value,
                     bindings::ExceptionState& exception_state);
  bool DeleteForBinding(const std::u16string& key);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();
  std::vector<v8::Local<v8::Value>> HighlightsFromPoint(
      float x,
      float y,
      const bindings::HighlightsFromPointOptions& options);

 private:
  // HighlightRegistryMapEntry, in the list.
  class Entry;
  class IterationSource;

  Entry* Find(const std::u16string& name) const;

  // The window whose document the hit test reads, as Blink's supplement has.
  const cppgc::Member<Window> window_;

  LiveList<Entry> entries_;
  // The entries of `entries_` by name, untraced, so that a name is found
  // without a scan, as Blink's HeapLinkedHashSet finds it.
  absl::flat_hash_map<std::u16string, Entry*> entries_by_name_;
  // How many settings of a name it has had.
  uint64_t highlights_registered_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HIGHLIGHT_REGISTRY_H_
