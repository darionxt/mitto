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
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.h
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry_map_entry.h
// Upstream: third_party/blink/renderer/core/editing/markers/document_marker_controller.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc
// Upstream: third_party/blink/renderer/core/dom/static_range.cc

#include "mitto/dom/highlight_registry.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <tuple>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_highlight_registry.h"
#include "mitto/bindings/v8_opaque_range.h"
#include "mitto/dom/abstract_range.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_from_point.h"
#include "mitto/dom/highlight.h"
#include "mitto/dom/node.h"
#include "mitto/dom/opaque_range.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/text_geometry.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

class HighlightRegistry::Entry final : public cppgc::GarbageCollected<Entry> {
 public:
  Entry(const std::u16string& name,
        Highlight* highlight,
        uint64_t registration_position)
      : name(name),
        highlight(highlight),
        registration_position(registration_position) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(highlight);
    visitor->Trace(previous);
    visitor->Trace(next);
  }

  const std::u16string name;
  cppgc::Member<Highlight> highlight;
  // Its setting's count, which Chrome's painting reads to stack Highlights
  // of one priority.
  uint64_t registration_position;
  cppgc::Member<Entry> previous;
  cppgc::Member<Entry> next;
};

class HighlightRegistry::IterationSource final
    : public bindings::PairIterationSource {
 public:
  IterationSource(HighlightRegistry& registry,
                  LiveCollectionIterator<Entry>* iterator)
      : registry_(&registry), iterator_(iterator) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(registry_);
    visitor->Trace(iterator_);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    Entry* const entry =
        iterator_->AdvanceAndGetNext(registry_->entries_.head());
    if (!entry) {
      return false;
    }
    if (kind != bindings::PairIterationKind::kValue) {
      *key = bindings::ToV8String(isolate, entry->name);
    }
    if (kind != bindings::PairIterationKind::kKey) {
      *value = bindings::ToV8(isolate, entry->highlight.Get());
    }
    return true;
  }

 private:
  const cppgc::Member<HighlightRegistry> registry_;
  const cppgc::Member<LiveCollectionIterator<Entry>> iterator_;
};

namespace {

// `abstract_range` as an OpaqueRange, or null.
const OpaqueRange* AsOpaqueRange(const AbstractRange& abstract_range) {
  return abstract_range.GetWrapperTypeInfo() ==
                 &bindings::V8OpaqueRange::kWrapperTypeInfo
             ? static_cast<const OpaqueRange*>(&abstract_range)
             : nullptr;
}

// The text control that has `node` in the user agent's shadow tree, or null.
TextControlElement* TextControlAround(const Node& node) {
  return node.IsInUserAgentShadowRoot() ? AsTextControl(*node.OwnerShadowHost())
                                        : nullptr;
}

// Resolves `abstract_range`, a paintable one, to an EphemeralRange for geometry
// queries, after the hit test has laid out `document`. That of an OpaqueRange
// is in the inner editor of its control, and null if its offsets can't be
// resolved. A control that was adopted since is in another document, which
// waits for its layout still.
EphemeralRange ResolveEphemeralRange(const AbstractRange& abstract_range,
                                     const Document& document) {
  if (const OpaqueRange* const opaque_range = AsOpaqueRange(abstract_range)) {
    return &opaque_range->GetElement()->GetDocument() == &document
               ? opaque_range->GetRangeForValueInLayout()
               : opaque_range->GetRangeForValue();
  }
  return EphemeralRange(
      Position(abstract_range.StartContainer(), abstract_range.StartOffset()),
      Position(abstract_range.EndContainer(), abstract_range.EndOffset()));
}

// HighlightRegistry::IsAbstractRangePaintable(), of a document's ranges: those
// whose boundary points are connected, apart and in order, as a StaticRange
// may not be, which StaticRange::IsValid() checks. A StaticRange keeps no
// document here, so the document of its start stands for the one whose realm
// made it, which only a range of another frame's realm tells apart.
bool IsAbstractRangePaintable(const AbstractRange& abstract_range,
                              const Document& document) {
  if (const OpaqueRange* const opaque_range = AsOpaqueRange(abstract_range)) {
    const TextControlElement* const element = opaque_range->GetElement();
    return &opaque_range->OwnerDocument() == &document &&
           !opaque_range->Collapsed() && element && element->IsConnected();
  }

  Node* const start_container = abstract_range.StartContainer();
  Node* const end_container = abstract_range.EndContainer();
  if (!start_container || !end_container) {
    return false;
  }
  if (&start_container->GetDocument() != &document ||
      abstract_range.Collapsed()) {
    return false;
  }
  if (!start_container->IsConnected() || !end_container->IsConnected()) {
    return false;
  }
  if (abstract_range.StartOffset() >
          AbstractRange::LengthOfContents(*start_container) ||
      abstract_range.EndOffset() >
          AbstractRange::LengthOfContents(*end_container)) {
    return false;
  }
  bool disconnected = false;
  const int16_t order = ComparePositionsInDomTree(
      *start_container, abstract_range.StartOffset(), *end_container,
      abstract_range.EndOffset(), &disconnected);
  return !disconnected && order <= 0;
}

// Whether a character of `text` from `start` to `end` shows and is there once
// white space collapses. A ::first-letter can be hidden apart from the rest.
bool HasCharacters(const LayoutText& text, uint32_t start, uint32_t end) {
  if (text.Style().Visibility() != EVisibility::kVisible) {
    return false;
  }
  const OffsetMapping* const mapping = OffsetMapping::GetFor(&text);
  return mapping &&
         MapDOMOffsetToTextContentOffset(text, *mapping, &start, &end) &&
         start < end;
}

// Whether a marker of `range` would be in `text`, as
// DocumentMarkerController::AddMarkerInternal() makes one for each text that
// a TextIterator of the range emits: a character of the node that the range
// holds, that shows and that white space does not collapse away.
bool HasMarkerInNode(const EphemeralRange& range, Text& text) {
  const auto* layout_text = DynamicTo<LayoutText>(text.GetLayoutObject());
  if (!layout_text || range.IsNull()) {
    return false;
  }
  const Node& start_container = *range.StartPosition().ComputeContainerNode();
  const uint32_t start_offset =
      range.StartPosition().ComputeOffsetInContainerNode();
  const Node& end_container = *range.EndPosition().ComputeContainerNode();
  const uint32_t end_offset =
      range.EndPosition().ComputeOffsetInContainerNode();
  // Most ranges of a search lie in a part of the tree that does not hold
  // `text`. To compare their ends with it would walk over all the siblings
  // between, for each of them.
  const Node* common_ancestor = &start_container;
  while (common_ancestor &&
         !common_ancestor->IsInclusiveAncestorOf(end_container)) {
    common_ancestor = common_ancestor->ParentNode();
  }
  if (!common_ancestor || !common_ancestor->IsInclusiveAncestorOf(text)) {
    return false;
  }
  const uint32_t length = text.Length();
  bool disconnected = false;
  if (ComparePositionsInDomTree(end_container, end_offset, text, 0,
                                &disconnected) <= 0 ||
      ComparePositionsInDomTree(start_container, start_offset, text, length,
                                &disconnected) >= 0 ||
      disconnected) {
    return false;
  }
  const uint32_t start = &start_container == &text ? start_offset : 0;
  const uint32_t end = &end_container == &text ? end_offset : length;
  const LayoutText* const first_letter = layout_text->GetFirstLetterPart();
  if (!first_letter) {
    return HasCharacters(*layout_text, start, end);
  }
  // The iterator emits the text of the ::first-letter and the rest apart.
  const uint32_t rest_start = To<LayoutTextFragment>(layout_text)->Start();
  return (start < rest_start &&
          HasCharacters(*first_letter, start, std::min(end, rest_start))) ||
         (end > rest_start &&
          HasCharacters(*layout_text, std::max(start, rest_start) - rest_start,
                        end - rest_start));
}

// ComputeTextBounds(): the quads of the text of each node that the range holds,
// in the view's coordinates.
std::vector<gfx::QuadF> ComputeTextBounds(const EphemeralRange& range) {
  const Position& start_position = range.StartPosition();
  const Position& end_position = range.EndPosition();
  Node* const start_container = start_position.ComputeContainerNode();
  DCHECK(start_container);
  Node* const end_container = end_position.ComputeContainerNode();
  DCHECK(end_container);

  std::vector<gfx::QuadF> result;
  Node* const past_last = end_position.NodeAsRangePastLastNode();
  for (Node* node = start_position.NodeAsRangeFirstNode();
       node && node != past_last; node = node->NextInTree(nullptr)) {
    const auto* layout_text = DynamicTo<LayoutText>(node->GetLayoutObject());
    if (!layout_text) {
      continue;
    }
    const uint32_t start_offset =
        node == start_container ? start_position.OffsetInContainerNode() : 0;
    const uint32_t end_offset = node == end_container
                                    ? end_position.OffsetInContainerNode()
                                    : std::numeric_limits<uint32_t>::max();
    AbsoluteQuadsForRange(*layout_text, result, start_offset, end_offset);
  }
  return result;
}

}  // namespace

HighlightRegistry* HighlightRegistry::From(Window& window) {
  return window.Highlights();
}

HighlightRegistry::HighlightRegistry(Window& window) : window_(&window) {}

HighlightRegistry::~HighlightRegistry() = default;

const bindings::WrapperTypeInfo* HighlightRegistry::GetWrapperTypeInfo() const {
  return &bindings::V8HighlightRegistry::kWrapperTypeInfo;
}

void HighlightRegistry::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(entries_);
}

HighlightRegistry::Entry* HighlightRegistry::Find(
    const std::u16string& name) const {
  const auto found = entries_by_name_.find(name);
  return found == entries_by_name_.end() ? nullptr : found->second;
}

bool HighlightRegistry::GetMapEntry(const std::u16string& key,
                                    Highlight*& value) const {
  Entry* const entry = Find(key);
  if (!entry) {
    return false;
  }
  value = entry->highlight.Get();
  return true;
}

bool HighlightRegistry::Has(const std::u16string& key) const {
  return Find(key) != nullptr;
}

void HighlightRegistry::SetForBinding(
    const std::u16string& key,
    Highlight* value,
    bindings::ExceptionState& exception_state) {
  // A name set again keeps its place, as a Map's key does, and takes a new
  // count, so that its Highlight stacks above those set before.
  if (Entry* const entry = Find(key)) {
    entry->highlight = value;
    entry->registration_position = highlights_registered_++;
    return;
  }
  Entry* const entry = bindings::MakeGarbageCollected<Entry>(
      key, value, highlights_registered_++);
  entries_.Append(entry);
  entries_by_name_.emplace(key, entry);
}

bool HighlightRegistry::DeleteForBinding(const std::u16string& key) {
  const auto found = entries_by_name_.find(key);
  if (found == entries_by_name_.end()) {
    return false;
  }
  entries_.Remove(found->second);
  entries_by_name_.erase(found);
  return true;
}

void HighlightRegistry::ClearForBinding() {
  entries_.Clear();
  entries_by_name_.clear();
}

bindings::PairIterationSource* HighlightRegistry::CreateIterationSource() {
  return bindings::MakeGarbageCollected<IterationSource>(
      *this, entries_.CreateIterator());
}

std::vector<v8::Local<v8::Value>> HighlightRegistry::HighlightsFromPoint(
    float x,
    float y,
    const bindings::HighlightsFromPointOptions& options) {
  Document* const document = window_->Document();
  if (!document) {
    return {};
  }

  const std::optional<HitTestResult> result = HitTestInDocument(
      *document, x, y, "HighlightRegistry.prototype.highlightsFromPoint");
  Node* hit_node = result ? result->InnerNode() : nullptr;
  if (!hit_node) {
    return {};
  }

  // For form controls, hit testing may return the inner editor element instead
  // of its text node child. Walk to the first text node child if the hit node
  // is the inner editor.
  const TextControlElement* const text_control = TextControlAround(*hit_node);
  if (text_control && hit_node == text_control->InnerEditorElement()) {
    Node* text_child = hit_node->FirstChild();
    while (text_child && !text_child->IsTextNode()) {
      text_child = text_child->NextSibling();
    }
    if (text_child) {
      hit_node = text_child;
    }
  }

  if (!hit_node->IsTextNode()) {
    return {};
  }

  // If the node hit is in a shadow tree whose root is not in |options|, we
  // should return no highlights. For text control UA shadow roots, we check
  // the text control's enclosing tree scope instead, since UA shadow roots
  // can't be passed in |options|.
  ShadowRoot* const scope = text_control ? text_control->ContainingShadowRoot()
                                         : hit_node->ContainingShadowRoot();
  if (scope && !std::ranges::contains(options.shadow_roots, scope)) {
    return {};
  }

  // HighlightRegistry::ValidateHighlightMarkers() makes the markers that
  // active_highlights_in_node_ lists by node, which the hit test's lifecycle
  // update brings up to date: the entries whose Highlights have a marker in
  // the node hit.
  Text& hit_text = static_cast<Text&>(*hit_node);
  CPPGC_PLUGIN_IGNORE("|entries_| holds them.")
  std::vector<Entry*> entries_at_hit_node;
  for (Entry* entry = entries_.head(); entry; entry = entry->next.Get()) {
    for (AbstractRange* const abstract_range : entry->highlight->GetRanges()) {
      // The nodes of an OpaqueRange are all in its own control.
      if (const OpaqueRange* const opaque_range =
              AsOpaqueRange(*abstract_range);
          opaque_range && opaque_range->GetElement() != text_control) {
        continue;
      }
      if (IsAbstractRangePaintable(*abstract_range, *document) &&
          HasMarkerInNode(ResolveEphemeralRange(*abstract_range, *document),
                          hit_text)) {
        entries_at_hit_node.push_back(entry);
        break;
      }
    }
  }
  if (entries_at_hit_node.empty()) {
    return {};
  }
  // CompareOverlayStackingPosition(): the higher priority above, and of one
  // priority, the one set later.
  std::ranges::sort(entries_at_hit_node, [](const Entry* a, const Entry* b) {
    return std::tuple(a->highlight->Priority(), a->registration_position) >
           std::tuple(b->highlight->Priority(), b->registration_position);
  });

  // |x| and |y| are in CSS pixels, which need to be converted to physical
  // pixels to determine if they're inside layout rectangles.
  gfx::PointF hit_point(x, y);
  hit_point.Scale(document->GetStyleEngine()->InitialZoom());

  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  std::vector<v8::Local<v8::Value>> highlight_hit_results;
  for (const Entry* const entry : entries_at_hit_node) {
    Highlight* const highlight = entry->highlight.Get();
    CPPGC_PLUGIN_IGNORE("|highlight| holds them.")
    std::vector<AbstractRange*> highlight_ranges_hit;
    for (AbstractRange* const abstract_range : highlight->GetRanges()) {
      // If the range starts and ends in a different tree scope than the hit
      // node (i.e., the range encloses a shadow tree), do not return it when
      // the hit is on a node inside that shadow tree. Only consider ranges
      // within the same tree scope as the hit node. OpaqueRanges are internal
      // to a text control and always share the hit node's effective scope.
      if (!IsAbstractRangePaintable(*abstract_range, *document)) {
        continue;
      }
      if (!AsOpaqueRange(*abstract_range) &&
          abstract_range->StartContainer()->ContainingShadowRoot() !=
              hit_node->ContainingShadowRoot()) {
        continue;
      }

      const EphemeralRange range =
          ResolveEphemeralRange(*abstract_range, *document);
      if (range.IsNull()) {
        continue;
      }
      const std::vector<gfx::QuadF> quads = ComputeTextBounds(range);
      if (std::ranges::any_of(quads, [&](const gfx::QuadF& quad) {
            return quad.Contains(hit_point);
          })) {
        highlight_ranges_hit.push_back(abstract_range);
      }
    }

    if (!highlight_ranges_hit.empty()) {
      // HighlightHitResult, as Blink's ToV8 of a dictionary writes it.
      const v8::Local<v8::Object> highlight_hit_result =
          v8::Object::New(isolate);
      std::ignore = highlight_hit_result->CreateDataProperty(
          context, v8::String::NewFromUtf8Literal(isolate, "highlight"),
          bindings::ToV8(isolate, highlight));
      std::ignore = highlight_hit_result->CreateDataProperty(
          context, v8::String::NewFromUtf8Literal(isolate, "ranges"),
          bindings::ToV8Array(isolate, highlight_ranges_hit));
      highlight_hit_results.push_back(highlight_hit_result);
    }
  }

  return highlight_hit_results;
}

}  // namespace mitto
