// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which properties the cascade is working out, so that it finds the values that
// go around in a circle.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_resolver.h
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_resolver.cc

#ifndef MITTO_STYLE_CASCADE_RESOLVER_H_
#define MITTO_STYLE_CASCADE_RESOLVER_H_

#include <stddef.h>

#include <limits>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_pending_substitution_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value.h"
#include "mitto/style/css_property_ref.h"

namespace mitto {

class CascadeResolver {
  STACK_ALLOCATED();

 public:
  CascadeResolver();
  CascadeResolver(const CascadeResolver&) = delete;
  CascadeResolver& operator=(const CascadeResolver&) = delete;
  ~CascadeResolver();

  // Whether the property's value is being worked out further up the stack.
  bool IsLocked(const CssPropertyRef& property) const {
    return Find(property) != kNone;
  }

  // Says whether a reference to the property goes around in a circle. If it
  // does, every property from that one up the stack is in the circle, which
  // InCycle() says for each as the stack unwinds.
  bool DetectCycle(const CssPropertyRef& property);
  bool InCycle() const {
    return stack_.size() > cycle_start_ && stack_.size() <= cycle_end_;
  }

  // Locks a property, which nothing else has locked.
  class AutoLock {
    STACK_ALLOCATED();

   public:
    AutoLock(const CssPropertyRef& property, CascadeResolver& resolver);
    AutoLock(const AutoLock&) = delete;
    AutoLock& operator=(const AutoLock&) = delete;
    ~AutoLock();

   private:
    CascadeResolver& resolver_;
  };

  // The flags of the properties that have been set from the author's sheets.
  CssProperty::Flags author_flags() const { return author_flags_; }
  void AddAuthorFlags(CssProperty::Flags flags) { author_flags_ |= flags; }

  // The longhands of the last shorthand with references that was parsed, since
  // its other longhands follow it.
  struct ShorthandCache {
    ShorthandCache();
    ~ShorthandCache();

    scoped_refptr<const CssPendingSubstitutionValue> value;
    std::vector<CssPropertyValue> longhands;
  };
  ShorthandCache& shorthand_cache() { return shorthand_cache_; }

 private:
  static constexpr size_t kNone = std::numeric_limits<size_t>::max();

  size_t Find(const CssPropertyRef& property) const;

  std::vector<CssPropertyRef> stack_;
  // The circle holds the places of the stack from the start on, while it is no
  // higher than the end.
  size_t cycle_start_ = kNone;
  size_t cycle_end_ = kNone;
  CssProperty::Flags author_flags_ = 0;
  ShorthandCache shorthand_cache_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CASCADE_RESOLVER_H_
