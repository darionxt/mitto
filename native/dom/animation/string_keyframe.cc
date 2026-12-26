// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2011, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Levin <levin@chromium.org>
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

#include "mitto/dom/animation/string_keyframe.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "base/memory/ref_counted.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/animation/animation_input_helpers.h"
#include "mitto/style/logical_property.h"

namespace mitto {

namespace {

CssPropertyId ToPhysical(CssPropertyId id, WritingDirectionMode direction) {
  const CssProperty& property = CssProperty::Get(id);
  return property.IsLogical()
             ? ResolveSurrogate(property, direction.GetWritingMode(),
                                direction.Direction())
             : id;
}

}  // namespace

StringKeyframe::Input::Input(CssPropertyName property)
    : name(std::move(property)) {}

StringKeyframe::Input::Input(const Input&) = default;

StringKeyframe::Input::Input(Input&&) = default;

StringKeyframe::Input& StringKeyframe::Input::operator=(const Input&) = default;

StringKeyframe::Input& StringKeyframe::Input::operator=(Input&&) = default;

StringKeyframe::Input::~Input() = default;

std::u16string StringKeyframe::Input::CssText(
    const bindings::RuntimeFeatureSet& features) const {
  return longhands ? longhands->GetPropertyValue(name, features)
                   : value->CssText();
}

StringKeyframe::StringKeyframe() = default;

StringKeyframe::StringKeyframe(const StringKeyframe&) = default;

StringKeyframe::~StringKeyframe() = default;

bool StringKeyframe::SetPropertyValue(const CssPropertyName& property,
                                      std::u16string_view value,
                                      const CssParserContext& context) {
  using SetResult = MutableCssPropertyValueSet::SetResult;
  const auto values = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  Input input(property);
  if (property.IsCustomProperty()) {
    if (!value.empty() &&
        ParseCssValueForCustomProperty(
            *values, property.custom_property_name(), value,
            /*important=*/false, context,
            /*is_animation_tainted=*/true) == SetResult::kParseError) {
      return false;
    }
    input.value = values->GetPropertyCssValue(property);
  } else {
    DCHECK(!CssProperty::Get(property.id()).IsAnimationAffecting());
    if (!value.empty() &&
        ParseCssValue(*values, property.id(), value, /*important=*/false,
                      context) == SetResult::kParseError) {
      return false;
    }
    if (CssProperty::Get(property.id()).IsShorthand()) {
      // One set to the empty string is there with no longhands, as in Blink.
      input.longhands = values;
      input.is_logical =
          !values->empty() &&
          CssProperty::Get(values->Properties().front().PropertyId())
              .IsLogical();
    } else {
      input.value = values->GetPropertyCssValue(property);
      input.is_logical = CssProperty::Get(property.id()).IsLogical();
    }
  }
  if (!input.value && !input.longhands) {
    return true;
  }
  inputs_.Set({property, std::move(input)});
  property_values_ = nullptr;
  return true;
}

void StringKeyframe::SetPropertyValue(const CssPropertyName& property,
                                      scoped_refptr<const CssValue> value) {
  DCHECK(value);
  DCHECK(property.IsCustomProperty() ||
         !(CssProperty::Get(property.id()).IsAnimationAffecting() ||
           CssProperty::Get(property.id()).IsShorthand() ||
           CssProperty::Get(property.id()).IsLogical()));
  Input input(property);
  input.value = std::move(value);
  inputs_.Set({property, std::move(input)});
  property_values_ = nullptr;
}

void StringKeyframe::RemoveCustomProperty(const CssPropertyName& property) {
  DCHECK(property.IsCustomProperty());
  inputs_.Erase(property);
  property_values_ = nullptr;
}

bool StringKeyframe::HasLogicalProperty() const {
  return std::ranges::any_of(inputs_.InOrder(), [](const auto* entry) {
    return entry->value.is_logical;
  });
}

bool StringKeyframe::SetLogicalPropertyResolutionContext(
    WritingDirectionMode writing_direction) {
  if (writing_direction_ == writing_direction) {
    return false;
  }
  writing_direction_ = writing_direction;
  if (!HasLogicalProperty()) {
    return false;
  }
  property_values_ = nullptr;
  return true;
}

base::span<const CssPropertyValue> StringKeyframe::PropertyValues() const {
  return EnsurePropertyValues().Properties();
}

std::unique_ptr<Keyframe> StringKeyframe::Clone() const {
  return CloneAsString();
}

std::unique_ptr<StringKeyframe> StringKeyframe::CloneAsString() const {
  return base::WrapUnique(new StringKeyframe(*this));
}

void StringKeyframe::AddScriptMembers(v8::Isolate* isolate,
                                      const Element* target,
                                      ScriptMembers& members) const {
  Keyframe::AddScriptMembers(isolate, target, members);
  const bindings::RuntimeFeatureSet& features =
      bindings::PerIsolateData::From(isolate)->features();
  for (const auto* const entry : inputs_.InOrder()) {
    members.emplace_back(
        base::UTF16ToUTF8(CssPropertyToKeyframeAttribute(entry->name)),
        bindings::ToV8String(isolate, entry->value.CssText(features)));
  }
}

// static
bool StringKeyframe::HasLowerPriority(const Input* a, const Input* b) {
  if (a->IsShorthand() != b->IsShorthand()) {
    return a->IsShorthand();
  }
  if (a->is_logical != b->is_logical) {
    return a->is_logical;
  }
  // The shorthand that sets more longhands.
  return a->IsShorthand() && a->longhands->size() > b->longhands->size();
}

const CssPropertyValueSet& StringKeyframe::EnsurePropertyValues() const {
  if (property_values_) {
    return *property_values_;
  }

  const auto values = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  std::vector<const Input*> standard;
  for (const auto* const entry : inputs_.InOrder()) {
    if (entry->name.IsCustomProperty()) {
      values->SetLonghandProperty(
          CssPropertyValue(entry->name, entry->value.value));
    } else {
      standard.push_back(&entry->value);
    }
  }
  std::ranges::stable_sort(standard, &HasLowerPriority);

  const auto set_physical = [&](CssPropertyId id,
                                scoped_refptr<const CssValue> value) {
    values->SetLonghandProperty(CssPropertyValue(
        CssPropertyName(ToPhysical(id, writing_direction_)), std::move(value)));
  };
  for (const Input* const input : standard) {
    if (!input->IsShorthand()) {
      set_physical(input->name.id(), input->value);
    } else if (input->is_logical) {
      for (const CssPropertyValue& longhand : input->longhands->Properties()) {
        set_physical(longhand.PropertyId(), longhand.ValueRef());
      }
    } else {
      values->MergeAndOverrideOnConflict(*input->longhands);
    }
  }
  property_values_ = values;
  return *property_values_;
}

}  // namespace mitto
