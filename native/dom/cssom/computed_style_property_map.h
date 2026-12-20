// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The map of an element's computed style, which a page can only read. Each
// read asks for the value as it is then.
//
// Upstream: third_party/blink/renderer/core/css/cssom/computed_style_property_map.h
// Upstream: third_party/blink/renderer/core/css/cssom/computed_style_property_map.cc

#ifndef MITTO_DOM_CSSOM_COMPUTED_STYLE_PROPERTY_MAP_H_
#define MITTO_DOM_CSSOM_COMPUTED_STYLE_PROPERTY_MAP_H_

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/style_property_map_read_only.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class Document;
class Element;

// https://drafts.css-houdini.org/css-typed-om-1/#computed-stylepropertymapreadonly-objects
class ComputedStylePropertyMap final : public StylePropertyMapReadOnly {
 public:
  explicit ComputedStylePropertyMap(Element& element);
  ~ComputedStylePropertyMap() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // StylePropertyMapReadOnly. An element without a style, such as one out of
  // the document, has a map of nothing.
  uint32_t Size() const override;

 private:
  // StylePropertyMapReadOnly:
  scoped_refptr<const CssValue> ValueOf(
      const CssPropertyName& name) const override;
  std::u16string ShorthandText(CssPropertyId shorthand) const override;
  std::vector<Entry> Entries() const override;

  const cppgc::Member<Element> element_;
};

// The maps of an element, one for each document that it was read in: Blink
// keeps them in the documents.
class ComputedStyleMaps final
    : public cppgc::GarbageCollected<ComputedStyleMaps> {
 public:
  ComputedStyleMaps();
  ~ComputedStyleMaps();

  void Trace(cppgc::Visitor* visitor) const;

  // The map of `element` in the document that it is in.
  ComputedStylePropertyMap* MapOf(Element& element);
  // Node::WillMoveToNewDocument(): the element's map goes with it out of a
  // document that a frame shows into one that none does, unless the new one
  // has kept a map of the element.
  void DidMoveToNewDocument(const Document& old_document,
                            const Document& new_document);

 private:
  using MapInDocument = std::pair<cppgc::WeakMember<const Document>,
                                  cppgc::Member<ComputedStylePropertyMap>>;

  std::vector<MapInDocument>::iterator Find(const Document& document);

  std::vector<MapInDocument> maps_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_COMPUTED_STYLE_PROPERTY_MAP_H_
