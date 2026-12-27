// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/anchor_map.h
// Upstream: third_party/blink/renderer/core/layout/anchor_scope.cc
// Upstream: third_party/blink/renderer/core/layout/naming_scope.cc

#ifndef MITTO_LAYOUT_ANCHOR_MAP_H_
#define MITTO_LAYOUT_ANCHOR_MAP_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <unordered_map>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/transform_state.h"
#include "mitto/style/style_anchor_types.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class LayoutBox;
class LayoutObject;
class PhysicalFragment;

// What an anchor is found by: a name of a tree's style sheets, which
// `anchor-scope` can keep to the subtree of an element, or the element itself,
// where it is the implicit anchor of some box.
class AnchorKey {
  CPPGC_DISALLOW_NEW();

 public:
  AnchorKey() = default;
  // `name` where `user` gives it or asks for it, which is the box of an
  // element.
  static AnchorKey ForName(const ScopedCssName& name, const LayoutObject& user);
  static AnchorKey ForImplicitAnchor(const Element& anchor);

  bool operator==(const AnchorKey& other) const;
  size_t Hash() const;

  void Trace(cppgc::Visitor* visitor) const;

 private:
  // Empty for an implicit anchor.
  ScopedCssName name_;
  // The anchor, or the element that keeps the name to its subtree, or null.
  cppgc::Member<const Element> element_;
};

// An anchor, as the box sees it whose fragment has the map that it is in.
class AnchorReference final : public cppgc::GarbageCollected<AnchorReference> {
 public:
  AnchorReference(const Element& element,
                  const TransformState& transform_state,
                  bool is_out_of_flow,
                  bool has_running_transform_animation);
  AnchorReference(const AnchorReference&) = delete;
  AnchorReference& operator=(const AnchorReference&) = delete;
  ~AnchorReference();

  void Trace(cppgc::Visitor* visitor) const;

  const Element& GetElement() const { return *element_; }
  // Null once the anchor has no box.
  const LayoutObject* GetLayoutObject() const;
  // What surrounds the anchor in the border box of the map's, after the
  // transforms of the anchor and of what is around it there.
  PhysicalRect TransformedBoundingRect() const;
  bool IsOutOfFlow() const { return is_out_of_flow_; }
  // Whether an animation has the transform of the anchor, or of a box between
  // it and that of the map's.
  bool HasRunningTransformAnimation() const {
    return has_running_transform_animation_;
  }
  // The anchor of the same key before this one in the tree.
  const AnchorReference* Next() const { return next_.Get(); }

 private:
  friend class AnchorMap;

  // The anchor's own border box, carried up to that of the map's.
  TransformState transform_state_;
  const cppgc::Member<const Element> element_;
  cppgc::Member<AnchorReference> next_;
  const bool is_out_of_flow_;
  const bool has_running_transform_animation_;
};

// The anchors in a box, which the positioned boxes that it contains can use. A
// fragment holds it, and the box around takes it over, with all anchors of a
// key, as `anchor-scope` and the order of the tree can take the last one from a
// box.
class AnchorMap final : public cppgc::GarbageCollected<AnchorMap> {
 public:
  enum class SetOptions : uint8_t { kInFlow, kOutOfFlow };

  AnchorMap();
  AnchorMap(const AnchorMap&) = delete;
  AnchorMap& operator=(const AnchorMap&) = delete;
  ~AnchorMap();

  void Trace(cppgc::Visitor* visitor) const;

  bool IsEmpty() const { return entries_.empty(); }

  // The anchor of `key` for `query_box`: the last one that is laid out before
  // it. Null for none, and one returned has a box.
  //
  // In columns, positioned boxes are children of the columns rather than of
  // their containing blocks, so that the map may have anchors that `query_box`
  // cannot use. If its containing block is given, the containing block of the
  // anchor has to be in it.
  const AnchorReference* Find(const LayoutBox& query_box,
                              const LayoutObject* actual_containing_block,
                              const AnchorKey& key) const;

  // Adds the anchor whose box is `layout_object`, or another fragment of it.
  void Set(const AnchorKey& key,
           const LayoutObject& layout_object,
           const TransformState& transform_state,
           SetOptions options);
  // Adds those of `other`.
  void Merge(const AnchorMap& other);
  // Adds those in a child at `offset` of `container_object`, a box of
  // `container_size`.
  void SetFromChild(const PhysicalFragment& child,
                    PhysicalOffset offset,
                    const LayoutObject& container_object,
                    PhysicalSize container_size,
                    SetOptions options);

 private:
  struct Entry {
    CPPGC_DISALLOW_NEW();

   public:
    AnchorKey key;
    // The first of a list in the reverse order of the tree.
    cppgc::Member<AnchorReference> first;

    void Trace(cppgc::Visitor* visitor) const;
  };

  // Where `key` is in `entries_`.
  std::optional<size_t> Find(const AnchorKey& key) const;
  void Set(const AnchorKey& key, AnchorReference* reference);

  HeapValueVector<Entry> entries_;
  // By the hash of the key.
  std::unordered_multimap<size_t, size_t> index_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_ANCHOR_MAP_H_
