// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cascade of an element that no document has, for the tests of styles, as
// the TestCascade of Blink's style_cascade_test.cc.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade_test.cc

#ifndef MITTO_TEST_STYLE_TEST_CASCADE_H_
#define MITTO_TEST_STYLE_TEST_CASCADE_H_

#include <stdint.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/media_query.h"
#include "mitto/css/property_registry.h"
#include "mitto/css/style_rule.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/match_result.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

class ActiveInterpolations;

// What a custom property has that is invalid at computed-value time or that no
// declaration is for.
inline constexpr std::string_view kNoValue = "(none)";

// The fonts of the test table, whose one family is "Mitto Sample".
fonts::FontCache& TestFontCache();

// What a document has before any rule.
const ComputedStyle& TestInitialStyle();

// The style of an element with these declarations and no parent.
scoped_refptr<const ComputedStyle> TestStyle(std::string_view declarations);

// The text of a property's value, which is empty for none. The property is
// one of `features`.
std::string ComputedValueText(std::string_view property,
                              const ComputedStyle& style,
                              CssValuePhase phase,
                              const bindings::RuntimeFeatureSet& features =
                                  bindings::RuntimeFeatureSet::Stable());

struct AddOptions {
  CascadeOrigin origin = CascadeOrigin::kAuthor;
  uint16_t layer_order = CascadeLayerMap::kImplicitOuterLayerOrder;
};

// The cascade keeps the styles.
struct CascadeOptions {
  STACK_ALLOCATED();

 public:
  // The document's initial style if null.
  const ComputedStyle* parent_style = nullptr;
  // The element is the root if null.
  const ComputedStyle* root_style = nullptr;
  bool prefers_dark = false;
  bool quirks_mode = false;
  // The names and values of the element's attributes.
  std::vector<std::pair<std::string_view, std::string_view>> attributes;
  // A style sheet with the @function rules.
  std::string_view functions;
  // A style sheet with the @property rules of the document.
  std::string_view properties;
  // The features of the cascade, from parsing its declarations and function
  // rules to naming the properties of its values: the stable ones, with those
  // that are on and then without those that are off, each a list separated by
  // commas, as Chrome's --enable-blink-features and --disable-blink-features
  // give them.
  std::string_view enabled_features;
  std::string_view disabled_features;
};

class TestElement final : public StyleResolverState::ElementContext {
  STACK_ALLOCATED();

 public:
  TestElement(const CascadeOptions& options,
              const bindings::RuntimeFeatureSet& features);
  TestElement(const TestElement&) = delete;
  TestElement& operator=(const TestElement&) = delete;
  ~TestElement();

  std::optional<double> ContainerWidth() const override;
  std::optional<double> ContainerHeight() const override;
  double SiblingIndex(const Node* value_tree) const override;
  double SiblingCount(const Node* value_tree) const override;
  StyleTreeId TreeIdOf(const Node* value_tree) const override;
  double RandomBaseValue(const CssRandomKey& key) const override;
  bool SupportsBaseAppearance(AppearanceValue appearance) const override;
  bool IsFileSelectorButton() const override;
  const Node* Document() const override;
  const Node* FindTreeRoot(StyleTreeId tree) const override;
  const std::u16string* FindAttribute(std::u16string_view name) const override;
  FunctionMatch FindFunction(std::u16string_view name,
                             const Node* tree) const override;
  bool MatchesMediaQueries(const MediaQuerySet& queries) const override;
  bool MatchesContainerQueries(const ContainerQuerySet& queries) const override;

  // What names each random() so far, as CssRandomKey::ua_ident() has it.
  const std::vector<std::string>& random_keys() const { return random_keys_; }

 private:
  std::map<std::u16string, std::u16string, std::less<>> attributes_;
  const StyleRuleList functions_;
  mutable std::vector<std::string> random_keys_;
};

// The element is the second of five siblings in a container of 300 by 200
// pixels and a viewport of 800 by 600. Its declarations must come in the order
// of their origins, and before Apply(), which a test may call once.
class TestCascade {
  STACK_ALLOCATED();

 public:
  explicit TestCascade(const CascadeOptions& options = {});
  TestCascade(const TestCascade&) = delete;
  TestCascade& operator=(const TestCascade&) = delete;
  ~TestCascade();

  void Add(std::string_view declarations, const AddOptions& options = {});
  void Add(std::string_view declarations, CascadeOrigin origin);
  void Add(std::string_view name,
           std::string_view value,
           CascadeOrigin origin = CascadeOrigin::kAuthor);

  void Apply();
  // Apply() with the interpolations of animations on top.
  void ApplyWith(const ActiveInterpolations& interpolations);

  StyleResolverState& state() { return *state_; }
  const TestElement& element() const { return element_; }
  scoped_refptr<const ComputedStyle> Style() const;

  // Of any property, a custom one too.
  std::string ComputedValue(std::string_view name) const;

 private:
  // The state refers to it.
  const bindings::RuntimeFeatureSet features_;
  const std::unique_ptr<const PropertyRegistry> registry_;
  const scoped_refptr<const ComputedStyle> parent_style_;
  const scoped_refptr<const ComputedStyle> root_style_;
  const TestElement element_;
  MatchResult match_result_;
  std::optional<StyleResolverState> state_;
};

}  // namespace mitto

#endif  // MITTO_TEST_STYLE_TEST_CASCADE_H_
