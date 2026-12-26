// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS's properties, their names and what Blink's css_properties.json5 says of
// them, in tables that the style generator writes.
//
// An entry holds what Blink's CSSProperty holds and its subclass answers,
// without how a property parses, which css_property_parser.h has, or how a
// computed style holds it. Where Blink asks its global runtime-enabled
// features whether a property is there, a caller hands in the features of its
// Page.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_property.h
// Upstream: third_party/blink/renderer/core/css/properties/css_property.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_unresolved_property.h
// Upstream: third_party/blink/renderer/core/css/properties/css_exposure.h
// Upstream: third_party/blink/renderer/core/css/css_property_name.h
// Upstream: third_party/blink/renderer/core/css/css_property_name.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser.cc
// Upstream: third_party/blink/renderer/build/scripts/core/css/parser/templates/at_rule_descriptors.cc.tmpl

#ifndef MITTO_CSS_CSS_PROPERTY_H_
#define MITTO_CSS_CSS_PROPERTY_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

// Whether a property is for authors' style sheets, only for the user agent
// style sheets, or not there at all.
enum class CssExposure : uint8_t { kNone, kUaSheet, kWeb };

struct CssProperty {
  using Flags = uint64_t;

  // What css_properties.json5 says of each is in docs of its own at its top.
  static constexpr Flags kInterpolable = 1ull << 0;
  static constexpr Flags kCompositable = 1ull << 1;
  static constexpr Flags kDescriptor = 1ull << 2;
  static constexpr Flags kProperty = 1ull << 3;
  static constexpr Flags kShorthand = 1ull << 4;
  static constexpr Flags kLonghand = 1ull << 5;
  static constexpr Flags kInherited = 1ull << 6;
  static constexpr Flags kVisited = 1ull << 7;
  static constexpr Flags kInternal = 1ull << 8;
  static constexpr Flags kAnimation = 1ull << 9;
  static constexpr Flags kValidForFirstLetter = 1ull << 10;
  static constexpr Flags kValidForCue = 1ull << 11;
  static constexpr Flags kValidForMarker = 1ull << 12;
  static constexpr Flags kSurrogate = 1ull << 13;
  static constexpr Flags kAffectsFont = 1ull << 14;
  static constexpr Flags kBackground = 1ull << 15;
  static constexpr Flags kBorder = 1ull << 16;
  static constexpr Flags kBorderRadius = 1ull << 17;
  static constexpr Flags kValidForFirstLine = 1ull << 18;
  static constexpr Flags kHighlightColors = 1ull << 19;
  static constexpr Flags kVisitedHighlightColors = 1ull << 20;
  static constexpr Flags kSupportsIncrementalStyle = 1ull << 21;
  static constexpr Flags kIdempotent = 1ull << 22;
  static constexpr Flags kOverlapping = 1ull << 23;
  static constexpr Flags kLegacyOverlapping = 1ull << 24;
  static constexpr Flags kValidForKeyframe = 1ull << 25;
  static constexpr Flags kValidForPositionTry = 1ull << 26;
  static constexpr Flags kValidForHighlight = 1ull << 27;
  static constexpr Flags kAcceptsNumericLiteral = 1ull << 28;
  static constexpr Flags kValidForPermissionElement = 1ull << 29;
  static constexpr Flags kValidForPageContext = 1ull << 30;
  static constexpr Flags kValidForVisited = 1ull << 31;
  static constexpr Flags kValidForPermissionIcon = 1ull << 32;
  static constexpr Flags kPercentagesDependOnUsedValue = 1ull << 33;
  static constexpr Flags kPercentagesDoNotDependOnUsedValue = 1ull << 34;
  static constexpr Flags kIndependent = 1ull << 35;
  static constexpr Flags kAffectedByAll = 1ull << 36;
  static constexpr Flags kLayoutDependent = 1ull << 37;
  static constexpr Flags kIncludesCurrentColor = 1ull << 38;
  static constexpr Flags kTracksAnimatedSource = 1ull << 39;
  // Of its own there: what is_animation_affecting says, and every internal
  // property.
  static constexpr Flags kAnimationAffecting = 1ull << 40;

  // The entry of a property or an alias, which `id` must be.
  static const CssProperty& Get(CssPropertyId id);

  CssPropertyId id = CssPropertyId::kInvalid;
  // As css_properties.json5 spells it, and as a member of CSSStyleDeclaration.
  // A property that stands in for another one, `alternative`, has that one's.
  std::string_view name;
  std::string_view js_name;
  Flags flags = 0;
  // What separates the values of a property that takes a list, or '\0'.
  char separator = '\0';
  // The property an alias stands for.
  CssPropertyId aliased = CssPropertyId::kInvalid;
  // The property that takes the place of this one while it is exposed.
  CssPropertyId alternative = CssPropertyId::kInvalid;
  // The property that holds this one's value in a :visited style, and back.
  CssPropertyId visited = CssPropertyId::kInvalid;
  CssPropertyId unvisited = CssPropertyId::kInvalid;
  CssPropertyId surrogate_for = CssPropertyId::kInvalid;
  // The feature that must be on for the property to be there.
  std::optional<bindings::RuntimeFeature> feature;
  CssLogicalGroup logical_group = CssLogicalGroup::kNone;
  CssLogicalResolver logical_resolver = CssLogicalResolver::kNone;

  constexpr bool Has(Flags wanted) const { return (flags & wanted) == wanted; }
  constexpr bool IsShorthand() const { return Has(kShorthand); }
  constexpr bool IsLonghand() const { return Has(kLonghand); }
  constexpr bool IsDescriptor() const { return Has(kDescriptor); }
  constexpr bool IsProperty() const { return Has(kProperty); }
  constexpr bool IsInherited() const { return Has(kInherited); }
  // Whether no animation may set it.
  constexpr bool IsAnimationAffecting() const {
    return Has(kAnimationAffecting);
  }
  constexpr bool IsRepeated() const { return separator != '\0'; }
  // Whether it is a side of its group in the flow's directions, such as
  // margin-block-start, and so stands for one of the group's other members.
  constexpr bool IsLogical() const {
    return logical_group != CssLogicalGroup::kNone && Has(kSurrogate);
  }

  CssExposure Exposure(const bindings::RuntimeFeatureSet& features) const;
  bool IsWebExposed(const bindings::RuntimeFeatureSet& features) const {
    return Exposure(features) == CssExposure::kWeb;
  }
  bool IsExposedInMode(const bindings::RuntimeFeatureSet& features,
                       CssParserMode mode) const;
  // Whether the `all` shorthand sets it.
  bool IsAffectedByAll(const bindings::RuntimeFeatureSet& features) const;
};

// The name of a property in a sorted table, and its ID.
struct CssPropertyNameEntry {
  std::string_view name;
  CssPropertyId id;
};

// Every property and alias, by its ID.
base::span<const CssProperty> CssPropertyTable();
// Those with a name of their own, in the order of the names.
base::span<const CssPropertyNameEntry> CssPropertyNames();
// The descriptors of at-rules, such as src, in the order of the names, each
// with the property of its name, whether or not a page has that.
base::span<const CssPropertyNameEntry> CssDescriptorNames();
// The properties that getComputedStyle() lists, in its order. Each is there
// only if the features expose it.
base::span<const CssPropertyId> ComputableCssProperties();

constexpr bool IsCssPropertyAlias(CssPropertyId id) {
  return static_cast<int>(id) > kLastCssPropertyId;
}

// The property that `id` stands for, or `id` itself if it is no alias.
CssPropertyId ResolveCssPropertyId(CssPropertyId id);

// The property or alias that `name` names in any case, kVariable if it is the
// name of a custom property, or kInvalid if it is not there in `mode`.
CssPropertyId UnresolvedCssPropertyId(
    std::u16string_view name,
    const bindings::RuntimeFeatureSet& features,
    CssParserMode mode = CssParserMode::kHtmlStandardMode);

// As UnresolvedCssPropertyId(), with the property in the place of an alias.
CssPropertyId CssPropertyIdFromName(
    std::u16string_view name,
    const bindings::RuntimeFeatureSet& features);

// The property that stands for the descriptor that `name` names in any case, as
// Blink keeps descriptors, kVariable for the name of a custom property, or
// kInvalid if no at-rule has a descriptor of the name.
CssPropertyId CssDescriptorIdFromName(std::u16string_view name);

// The name of a property or of a custom property.
class CssPropertyName {
 public:
  // `id` is neither kInvalid nor kVariable.
  explicit CssPropertyName(CssPropertyId id);
  explicit CssPropertyName(std::u16string custom_property_name);
  CssPropertyName(const CssPropertyName&);
  CssPropertyName(CssPropertyName&&);
  CssPropertyName& operator=(const CssPropertyName&);
  CssPropertyName& operator=(CssPropertyName&&);
  ~CssPropertyName();

  // The name that `name` spells, or nothing if no property has it.
  static std::optional<CssPropertyName> From(
      std::u16string_view name,
      const bindings::RuntimeFeatureSet& features);

  friend bool operator==(const CssPropertyName&,
                         const CssPropertyName&) = default;

  CssPropertyId id() const { return id_; }
  bool IsCustomProperty() const { return id_ == CssPropertyId::kVariable; }
  // Empty but for a custom property.
  const std::u16string& custom_property_name() const {
    return custom_property_name_;
  }
  std::u16string ToString() const;

 private:
  CssPropertyId id_;
  // Empty but for a custom property.
  std::u16string custom_property_name_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PROPERTY_H_
