// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Makes the OffsetMapping of a block's text, part by part as the text itself
// comes together.
//
// Upstream: third_party/blink/renderer/core/layout/inline/offset_mapping_builder.h
// Upstream: third_party/blink/renderer/core/layout/inline/offset_mapping_builder.cc

#ifndef MITTO_LAYOUT_INLINE_OFFSET_MAPPING_BUILDER_H_
#define MITTO_LAYOUT_INLINE_OFFSET_MAPPING_BUILDER_H_

#include <stdint.h>

#include "base/auto_reset.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class LayoutObject;
class LayoutText;

class OffsetMappingBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  // Mappings appended inside the scope are marked as from the given layout
  // object, or as from none. When multiple scopes nest, only the inner-most
  // scope is effective. At most one of them has a layout object.
  class SourceScope {
    CPPGC_STACK_ALLOCATED();

   public:
    SourceScope(OffsetMappingBuilder& builder,
                const LayoutObject* layout_object);
    SourceScope(const SourceScope&) = delete;
    SourceScope& operator=(const SourceScope&) = delete;
    ~SourceScope();

   private:
    OffsetMappingBuilder& builder_;
    const base::AutoReset<const LayoutObject*> layout_object_;
    const base::AutoReset<uint32_t> offset_;
  };

  OffsetMappingBuilder();
  OffsetMappingBuilder(const OffsetMappingBuilder&) = delete;
  OffsetMappingBuilder& operator=(const OffsetMappingBuilder&) = delete;
  ~OffsetMappingBuilder();

  // Appends characters that are in the text as they are in the node.
  void AppendIdentityMapping(uint32_t length);

  // Cancels an AppendIdentityMapping(1) that was outside of any source.
  void RevertIdentityMapping1();

  // Appends characters of the node that are not in the text.
  void AppendCollapsedMapping(uint32_t length);

  // Appends `dom_length` characters of the node that are `text_content_length`
  // in the text. One of the two is 1.
  void AppendVariableMapping(uint32_t dom_length, uint32_t text_content_length);

  // Takes the character at `space_offset` out of the text, as a collapsible
  // space at the end of an item goes away with what comes after it.
  void CollapseTrailingSpace(uint32_t space_offset);

  // Puts it back, as the first character of those of `layout_text` that are
  // collapsed at `offset`.
  void RestoreTrailingCollapsibleSpace(const LayoutText& layout_text,
                                       uint32_t offset);

  // Can be called once.
  const OffsetMapping* Build();

 private:
  void Append(OffsetMappingUnitType type,
              uint32_t dom_length,
              uint32_t text_content_length);

  HeapValueVector<OffsetMappingUnit> mapping_units_;

  // What the innermost scope is for, and the length of what was appended of it.
  const LayoutObject* current_layout_object_ = nullptr;
  uint32_t current_offset_ = 0;
  // Whether the last unit is of the current scope, so that it can grow.
  bool has_open_unit_ = false;

  uint32_t destination_length_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_OFFSET_MAPPING_BUILDER_H_
