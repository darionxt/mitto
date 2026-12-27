// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the cascade is working out, so that it finds the values that go around
// in a circle.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_resolver.h
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_resolver.cc

#ifndef MITTO_STYLE_CASCADE_RESOLVER_H_
#define MITTO_STYLE_CASCADE_RESOLVER_H_

#include <stddef.h>

#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_pending_substitution_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/style_rule.h"
#include "mitto/style/css_property_ref.h"

namespace mitto {

class CssVariableData;

class CascadeResolver {
  STACK_ALLOCATED();

 public:
  // What a reference can go through, and so a circle of them: a custom property
  // may refer to a function, which refers to an attribute that refers back to
  // the property.
  // https://drafts.csswg.org/css-variables-1/#cycles
  struct Node {
    STACK_ALLOCATED();

   public:
    enum class Type {
      kProperty,
      // attr()
      kAttribute,
      // var() in an @function, of one that it declares.
      kLocalVariable,
      // --name()
      kFunction,
    };

    static Node Property(const CssPropertyRef& property);
    static Node Attribute(std::u16string name);
    static Node LocalVariable(std::u16string name,
                              const StyleRuleFunction* function);
    static Node Function(const StyleRuleFunction* function);
    Node(const Node&);
    Node& operator=(const Node&);
    ~Node();

    bool IsSame(const Node& other) const;

    Type type;
    std::optional<CssPropertyRef> property;
    std::u16string name;
    const StyleRuleFunction* function = nullptr;
    // How many random() values of the value have been worked out along the way,
    // as one in the condition of if() is, so that the next ones count on.
    int random_value_count = 0;

   private:
    explicit Node(Type type);
  };

  CascadeResolver();
  CascadeResolver(const CascadeResolver&) = delete;
  CascadeResolver& operator=(const CascadeResolver&) = delete;
  ~CascadeResolver();

  // Whether the value of the node is being worked out further up the stack.
  bool IsLocked(const Node& node) const { return Find(node) != kNone; }
  bool IsLocked(const CssPropertyRef& property) const {
    return IsLocked(Node::Property(property));
  }

  // Says whether a reference to the node goes around in a circle. If it does,
  // every node from that one up the stack is in the circle, which InCycle()
  // says for each as the stack unwinds.
  bool DetectCycle(const Node& node);
  bool DetectCycle(const CssPropertyRef& property) {
    return DetectCycle(Node::Property(property));
  }
  bool InCycle() const {
    return stack_.size() > cycle_start_ && stack_.size() <= cycle_end_;
  }

  // The property whose value is being worked out, or null.
  const CssPropertyRef* CurrentProperty() const;
  // Whether var() puts `data` into that value. An animated one is no value for
  // the properties of animations and transitions.
  // https://drafts.csswg.org/css-variables/#animation-tainted
  bool AllowSubstitution(const CssVariableData& data) const;

  int RandomValueCount() const {
    return stack_.empty() ? 0 : stack_.back().random_value_count;
  }
  void SetRandomValueCount(int count) {
    if (!stack_.empty()) {
      stack_.back().random_value_count = count;
    }
  }

  // Each call of an @function has random() values of its own.
  int FunctionInvocationCount() const { return function_invocation_count_; }
  int NextFunctionInvocationCount() { return ++function_invocation_count_; }

  // Locks a node, which nothing else has locked.
  class AutoLock {
    STACK_ALLOCATED();

   public:
    AutoLock(const Node& node, CascadeResolver& resolver);
    AutoLock(const CssPropertyRef& property, CascadeResolver& resolver)
        : AutoLock(Node::Property(property), resolver) {}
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

  size_t Find(const Node& node) const;

  std::vector<Node> stack_;
  // The circle holds the places of the stack from the start on, while it is no
  // higher than the end.
  size_t cycle_start_ = kNone;
  size_t cycle_end_ = kNone;
  CssProperty::Flags author_flags_ = 0;
  int function_invocation_count_ = 0;
  ShorthandCache shorthand_cache_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CASCADE_RESOLVER_H_
