// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which character of a block's text stands for which character of its nodes.
// White space that collapses stands in the nodes only, and `text-transform` may
// turn one character into two.
//
// A place in the nodes is a node and an offset. In a text node the offset
// counts its characters. Anything else that the lines hold is one character,
// so that 0 is before it and 1 after it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/offset_mapping.h
// Upstream: third_party/blink/renderer/core/layout/inline/offset_mapping.cc

#ifndef MITTO_LAYOUT_INLINE_OFFSET_MAPPING_H_
#define MITTO_LAYOUT_INLINE_OFFSET_MAPPING_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "base/containers/span.h"
#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutObject;
class Node;

enum class OffsetMappingUnitType : uint8_t {
  // The two ranges have the same length, and the offsets are mapped one-to-one.
  kIdentity,
  // `text_content_start` and `text_content_end` are the same, as the characters
  // in the DOM range are collapsed.
  kCollapsed,
  // One character of the DOM range is several in the text, or several are one.
  kVariable,
};

// An OffsetMappingUnit indicates a "simple" offset mapping between dom offset
// range [dom_start, dom_end] of a layout object and text content offset range
// [text_content_start, text_content_end].
// See design doc https://goo.gl/CJbxky for details.
class OffsetMappingUnit {
  CPPGC_DISALLOW_NEW();

 public:
  OffsetMappingUnit() = default;
  OffsetMappingUnit(OffsetMappingUnitType type,
                    const LayoutObject& layout_object,
                    uint32_t dom_start,
                    uint32_t dom_end,
                    uint32_t text_content_start,
                    uint32_t text_content_end);

  void Trace(cppgc::Visitor* visitor) const;

  OffsetMappingUnitType GetType() const { return type_; }
  bool IsCollapsed() const {
    return type_ == OffsetMappingUnitType::kCollapsed;
  }

  const LayoutObject& GetLayoutObject() const { return *layout_object_; }
  // Null for the text of a pseudo-element.
  const Node* GetNode() const;
  uint32_t DOMStart() const { return dom_start_; }
  uint32_t DOMEnd() const { return dom_end_; }
  uint32_t TextContentStart() const { return text_content_start_; }
  uint32_t TextContentEnd() const { return text_content_end_; }

  // If the passed unit can be concatenated to |this| to create a bigger unit,
  // replaces |this| by the result and returns true; Returns false otherwise.
  bool Concatenate(const OffsetMappingUnit& other);

  uint32_t ConvertDOMOffsetToTextContent(uint32_t offset) const;
  uint32_t ConvertTextContentToFirstDOMOffset(uint32_t offset) const;
  uint32_t ConvertTextContentToLastDOMOffset(uint32_t offset) const;

 private:
  friend class OffsetMappingBuilder;

  OffsetMappingUnitType type_ = OffsetMappingUnitType::kIdentity;
  cppgc::Member<const LayoutObject> layout_object_;
  uint32_t dom_start_ = 0;
  uint32_t dom_end_ = 0;
  uint32_t text_content_start_ = 0;
  uint32_t text_content_end_ = 0;
};

class OffsetMapping final : public cppgc::GarbageCollected<OffsetMapping> {
 public:
  struct DOMPosition {
    CPPGC_STACK_ALLOCATED();

   public:
    const Node* node = nullptr;
    uint32_t offset = 0;
  };

  // `units` are in the order of the text.
  explicit OffsetMapping(HeapValueVector<OffsetMappingUnit> units);
  OffsetMapping(const OffsetMapping&) = delete;
  OffsetMapping& operator=(const OffsetMapping&) = delete;
  ~OffsetMapping();

  void Trace(cppgc::Visitor* visitor) const;

  // ------ Static getters for offset mapping objects  ------

  // The mapping of the block whose inline content holds the given
  // LayoutObject, or null if it has none or needs layout.
  static const OffsetMapping* GetFor(const LayoutObject*);

  base::span<const OffsetMappingUnit> GetUnits() const {
    return units_.AsSpan();
  }

  // ------ Mapping APIs from DOM to text content ------

  // The units of a node, or none if the lines do not hold it.
  base::span<const OffsetMappingUnit> GetMappingUnitsForNode(
      const Node& node) const;

  // Returns the OffsetMappingUnit whose DOM range contains the position.
  // If there are multiple qualifying units, returns the last one.
  const OffsetMappingUnit* GetMappingUnitForPosition(const Node& node,
                                                     uint32_t offset) const;

  // Returns all OffsetMappingUnits whose DOM ranges has non-empty (but
  // possibly collapsed) intersections with the passed in DOM range. If a unit
  // partially intersects the range, it is clamped with only the part within the
  // range returned.
  HeapValueVector<OffsetMappingUnit> GetMappingUnitsForDOMRange(
      const Node& node,
      uint32_t start_offset,
      uint32_t end_offset) const;

  // Returns the text content offset corresponding to the given position.
  // Returns nullopt when the position is not laid out in this context.
  std::optional<uint32_t> GetTextContentOffset(const Node& node,
                                               uint32_t offset) const;

  // Starting from the given position, searches for non-collapsed content in
  // the node in forward/backward direction and returns the offset before/after
  // it. Returns nullopt if there is no more non-collapsed content in the node.
  std::optional<uint32_t> StartOfNextNonCollapsedContent(const Node& node,
                                                         uint32_t offset) const;
  std::optional<uint32_t> EndOfLastNonCollapsedContent(const Node& node,
                                                       uint32_t offset) const;

  // Whether the character of the node right after or right before the position
  // is in the text content.
  bool IsBeforeNonCollapsedContent(const Node& node, uint32_t offset) const;
  bool IsAfterNonCollapsedContent(const Node& node, uint32_t offset) const;

  // ------ Mapping APIs from text content to DOM ------

  // Returns all OffsetMappingUnits whose text content ranges has non-empty
  // (but possibly collapsed) intersection with (start, end). Note that units
  // that only "touch" |start| or |end| are excluded.
  // Note: Returned range may include units for generated content.
  base::span<const OffsetMappingUnit> GetMappingUnitsForTextContentOffsetRange(
      uint32_t start,
      uint32_t end) const;

  // These APIs map a text content offset to DOM positions, or return nullopt
  // when both characters next to the offset are in generated content (list
  // markers, ::before/after, generated BiDi control characters, ...).
  // There can be multiple positions mapped to the same offset when, for
  // example, there are collapsed whitespaces. Hence, we have two APIs to
  // return the first/last one of them.
  std::optional<DOMPosition> GetFirstPosition(uint32_t offset) const;
  std::optional<DOMPosition> GetLastPosition(uint32_t offset) const;

 private:
  // Where the units of a node are.
  struct UnitRange {
    CPPGC_DISALLOW_NEW();

    void Trace(cppgc::Visitor* visitor) const;

    cppgc::Member<const Node> node;
    size_t start;
    size_t size;
  };

  const HeapValueVector<OffsetMappingUnit> units_;
  // Sorted by the addresses of the nodes.
  HeapValueVector<UnitRange> ranges_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_OFFSET_MAPPING_H_
