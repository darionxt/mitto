// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
//
// The computed style of an element: the rules that match it, in the order of
// the cascade's origins and trees, then the cascade, and what Chrome changes
// for the element's kind and its place in the tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.h

#ifndef MITTO_DOM_STYLE_RESOLVER_H_
#define MITTO_DOM_STYLE_RESOLVER_H_

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"

namespace mitto {

class ComputedStyle;
class Element;
class StyleEngine;

// The styles that the style of an element goes by.
struct StyleParents {
  STACK_ALLOCATED();

 public:
  // Those of the element's parent in the flat tree and of its nearest ancestor
  // there with a box, or what the document gives the root element.
  const ComputedStyle& parent;
  const ComputedStyle& layout_parent;
  // Null for the root element itself.
  const ComputedStyle* root = nullptr;
};

// StyleResolver::ResolveStyle(). `is_in_display_none` is whether the element is
// in an element with no box for it, and its style is only there to be read.
scoped_refptr<const ComputedStyle> ResolveStyle(Element& element,
                                                const StyleParents& parents,
                                                bool is_in_display_none,
                                                StyleEngine& engine);

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_RESOLVER_H_
