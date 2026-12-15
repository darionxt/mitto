// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2011 Research In Motion Limited. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// The declarations of one block: what a rule, a style attribute or a set of
// presentation attributes holds. Shorthands are there as their longhands, but
// for `all`, which would be several hundred: it is one entry, and stands for
// each property that it sets and that no later entry does.
//
// A CssPropertyValueSet that a parser hands out does not change, so that rules
// and style sheets can share it. Script changes a MutableCssPropertyValueSet,
// which MutableCopy() gives: whoever holds the set that others share takes a
// copy for its first change, and puts it in the set's place.
//
// Known Gap: it does not write a shorthand back from its longhands, or the
// whole block as text, which Blink's StylePropertySerializer does.
//
// Upstream: third_party/blink/renderer/core/css/css_property_value_set.h
// Upstream: third_party/blink/renderer/core/css/css_property_value_set.cc

#ifndef MITTO_CSS_CSS_PROPERTY_VALUE_SET_H_
#define MITTO_CSS_CSS_PROPERTY_VALUE_SET_H_

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value.h"

namespace mitto {

class MutableCssPropertyValueSet;

class CssPropertyValueSet : public base::RefCounted<CssPropertyValueSet> {
 public:
  // `properties` holds a property once at most.
  CssPropertyValueSet(std::vector<CssPropertyValue> properties,
                      CssParserMode mode);
  CssPropertyValueSet(const CssPropertyValueSet&) = delete;
  CssPropertyValueSet& operator=(const CssPropertyValueSet&) = delete;

  // Whether both hold equal values with the same importance in the same order.
  // As in Blink, it does not compare which properties they are for.
  bool operator==(const CssPropertyValueSet& other) const;

  CssParserMode mode() const { return mode_; }
  base::span<const CssPropertyValue> Properties() const { return properties_; }
  size_t size() const { return properties_.size(); }
  bool empty() const { return properties_.empty(); }

  std::optional<size_t> FindPropertyIndex(CssPropertyId id) const;
  std::optional<size_t> FindPropertyIndex(
      std::u16string_view custom_property_name) const;
  std::optional<size_t> FindPropertyIndex(const CssPropertyName& name) const;
  bool HasProperty(CssPropertyId id) const {
    return FindPropertyIndex(id).has_value();
  }
  bool HasAllProperty() const { return has_all_; }

  // The value of a declaration for `name` itself, or null.
  const CssValue* GetPropertyCssValue(const CssPropertyName& name) const;
  // Whether the property is there and important, or for a shorthand, whether
  // all of its longhands are.
  bool PropertyIsImportant(const CssPropertyName& name,
                           const bindings::RuntimeFeatureSet& features) const;
  // The shorthand whose value set the property, or kInvalid.
  CssPropertyId GetPropertyShorthand(CssPropertyId id) const;
  bool IsPropertyImplicit(CssPropertyId id) const;

  scoped_refptr<MutableCssPropertyValueSet> MutableCopy() const;

 protected:
  friend class base::RefCounted<CssPropertyValueSet>;
  virtual ~CssPropertyValueSet();

  std::vector<CssPropertyValue> properties_;
  bool has_all_ = false;

 private:
  const CssParserMode mode_;
};

class MutableCssPropertyValueSet final : public CssPropertyValueSet {
 public:
  // In the order of how much changed, so that the result of several changes is
  // the greatest.
  enum class SetResult {
    // Nothing changed, as the value did not parse.
    kParseError,
    // The value was there already. As in Blink, that is also the result of an
    // `all` that removed other properties but was there with the same value.
    kUnchanged,
    // A property that was there has another value.
    kModifiedExisting,
    // A property came, went or moved.
    kChangedPropertySet,
  };

  explicit MutableCssPropertyValueSet(CssParserMode mode);
  MutableCssPropertyValueSet(std::vector<CssPropertyValue> properties,
                             CssParserMode mode);

  // Puts `property`, which is no shorthand but `all`, in the place of the one
  // that is there, or else at the end. A logical property also goes to the end
  // where one of its group that maps another way came after it, such as
  // margin-left after margin-inline-start, as the later one wins.
  SetResult SetLonghandProperty(CssPropertyValue property);
  SetResult AddParsedProperties(base::span<const CssPropertyValue> properties);
  // As SetLonghandProperty(), unless the one that is there is important and
  // `property` is not. Returns whether it set it.
  bool AddRespectingCascade(const CssPropertyValue& property,
                            const bindings::RuntimeFeatureSet& features);
  // Sets each longhand of a shorthand to `value`, or the property itself.
  // `name` is not white-space, which no one value suits.
  void SetProperty(const CssPropertyName& name,
                   scoped_refptr<const CssValue> value,
                   bool important,
                   const bindings::RuntimeFeatureSet& features);
  void MergeAndOverrideOnConflict(const CssPropertyValueSet& other);

  // Removes the property, or the longhands of a shorthand. Returns whether one
  // was there, and puts the text of the value of a property, but not of a
  // shorthand, in `return_text` if it is not null.
  bool RemoveProperty(const CssPropertyName& name,
                      const bindings::RuntimeFeatureSet& features,
                      std::u16string* return_text = nullptr);
  bool RemovePropertiesInSet(base::span<const CssPropertyId> ids);
  void Clear();

 private:
  ~MutableCssPropertyValueSet() override;

  // The place of `id` to put a new value in, or nullopt to put it at the end,
  // once the one there is gone if the new one has to come later.
  std::optional<size_t> FindInsertionPointForId(CssPropertyId id);
  bool RemovePropertiesAffectedByAll();
  // Removes the properties for which `remove` is true, and returns whether any
  // went.
  template <typename Predicate>
  bool RemoveIf(Predicate remove);
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PROPERTY_VALUE_SET_H_
