// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004 Zack Rusin <zack@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2011 Sencha, Inc. All rights reserved.
// Copyright (C) 2015 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
// 02110-1301  USA
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Upstream: third_party/blink/renderer/core/css/computed_style_css_value_mapping.cc
// Upstream: third_party/blink/renderer/core/css/cssom/computed_style_property_map.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc

#include "mitto/dom/cssom/computed_style_property_map.h"

#include <algorithm>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/property_registry.h"
#include "mitto/dom/css_computed_style_declaration.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// What a map sorts its names by: properties come first, then those with a
// vendor's prefix and then custom ones.
std::tuple<int, std::u16string_view> SortKeyOf(std::u16string_view name) {
  const int group = name.starts_with(u"--")  ? 2
                    : name.starts_with(u'-') ? 1
                                             : 0;
  return {group, name};
}

void ReportKnownGap() {
  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->ReportKnownGapOfBehaviour("Element.prototype.computedStyleMap");
}

// Whether the element's document registers `name`, or any custom property for
// an empty one, whose computed value the cascade does not give yet: each custom
// property is tokens there.
bool IsRegistered(const Element& element, std::u16string_view name) {
  const PropertyRegistry* const registry =
      element.GetDocument().GetPropertyRegistry();
  return registry &&
         (name.empty() ? !registry->IsEmpty() : !!registry->Registration(name));
}

// Document::GetPage(): what stands for the document's page, the top-level frame
// of its frame tree, or null for a document that no window shows. The
// standalone program's window, which never has a frame, stands for a page of
// its own.
const void* PageOf(const Document& document) {
  if (!document.IsCurrentDocumentOfItsWindow()) {
    return nullptr;
  }
  const Window* const window = document.DefaultView();
  if (Frame* const frame = window->GetFrame()) {
    return &frame->Top();
  }
  return window->LostFrame() ? nullptr : window;
}

// CustomProperty::CSSValueFromComputedStyleInternal().
scoped_refptr<const CssValue> CustomPropertyValue(const ComputedStyle& style,
                                                  std::u16string_view name) {
  if (const CssValue* const value = style.GetVariableValue(name)) {
    return value;
  }
  const CssVariableData* const data = style.GetVariableData(name);
  return data ? base::MakeRefCounted<CssUnparsedDeclarationValue>(
                    base::WrapRefCounted(data), /*context=*/nullptr)
              : nullptr;
}

using NamedValues =
    std::vector<std::pair<CssPropertyName, scoped_refptr<const CssValue>>>;

// ComputedStyleCSSValueMapping::GetVariables().
NamedValues CustomPropertyValues(const ComputedStyle& style) {
  NamedValues values;
  for (const std::u16string& name : style.GetVariableNames()) {
    if (scoped_refptr<const CssValue> value =
            CustomPropertyValue(style, name)) {
      values.emplace_back(CssPropertyName(name), std::move(value));
    }
  }
  return values;
}

// The computed value of a property or a shorthand.
scoped_refptr<const CssValue> PropertyValue(const ComputedStyle& style,
                                            CssPropertyId property) {
  if (property == CssPropertyId::kPositionVisibility) {
    if (scoped_refptr<const CssValue> plural =
            PluralPositionVisibilityValue(style)) {
      return plural;
    }
  }
  scoped_refptr<const CssValue> value =
      ComputedValue(property, style, CssValuePhase::kComputedValue);
  if (!value && !HoldsValueOf(property)) {
    // No style has the value yet.
    ReportKnownGap();
  }
  return value;
}

}  // namespace

ComputedStylePropertyMap::ComputedStylePropertyMap(Element& element)
    : element_(&element) {}

ComputedStylePropertyMap::~ComputedStylePropertyMap() = default;

void ComputedStylePropertyMap::Trace(cppgc::Visitor* visitor) const {
  StylePropertyMapReadOnly::Trace(visitor);
  visitor->Trace(element_);
}

uint32_t ComputedStylePropertyMap::Size() const {
  const ComputedStyle* const style = element_->EnsureComputedStyle();
  if (style && IsRegistered(*element_, {})) {
    ReportKnownGap();
  }
  return style
             ? base::checked_cast<uint32_t>(ComputableProperties().size() +
                                            CustomPropertyValues(*style).size())
             : 0;
}

scoped_refptr<const CssValue> ComputedStylePropertyMap::ValueOf(
    const CssPropertyName& name) const {
  const ComputedStyle* const style = element_->EnsureComputedStyle();
  if (!style) {
    return nullptr;
  }
  if (!name.IsCustomProperty()) {
    return PropertyValue(*style, name.id());
  }
  if (IsRegistered(*element_, name.custom_property_name())) {
    ReportKnownGap();
  }
  return CustomPropertyValue(*style, name.custom_property_name());
}

std::u16string ComputedStylePropertyMap::ShorthandText(
    CssPropertyId shorthand) const {
  const ComputedStyle* const style = element_->EnsureComputedStyle();
  const scoped_refptr<const CssValue> value =
      style ? PropertyValue(*style, shorthand) : nullptr;
  return value ? value->CssText() : std::u16string();
}

std::vector<StylePropertyMapReadOnly::Entry> ComputedStylePropertyMap::Entries()
    const {
  const ComputedStyle* const style = element_->EnsureComputedStyle();
  if (!style) {
    return {};
  }
  if (IsRegistered(*element_, {})) {
    ReportKnownGap();
  }
  std::vector<Entry> entries = CustomPropertyValues(*style);
  for (const CssPropertyId property : ComputableProperties()) {
    if (scoped_refptr<const CssValue> value = PropertyValue(*style, property)) {
      entries.emplace_back(CssPropertyName(property), std::move(value));
    }
  }
  std::ranges::sort(entries, [](const Entry& a, const Entry& b) {
    const std::u16string a_name = a.first.ToString();
    const std::u16string b_name = b.first.ToString();
    return SortKeyOf(a_name) < SortKeyOf(b_name);
  });
  return entries;
}

// A map and the document that it was read in, which keeps the map only while
// the collector has not taken the document, and the next entry.
class ComputedStyleMaps::MapInDocument final
    : public cppgc::GarbageCollected<MapInDocument> {
 public:
  MapInDocument(const Document& document,
                ComputedStylePropertyMap& map,
                MapInDocument* next)
      : map_(&document, &map), next_(next) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(map_);
    visitor->Trace(next_);
  }

  // Null once the collector has taken the document.
  const Document* document() const { return map_.key.Get(); }
  ComputedStylePropertyMap* map() const { return map_.value.Get(); }
  MapInDocument* next() const { return next_.Get(); }
  void set_next(MapInDocument* next) { next_ = next; }

 private:
  cppgc::EphemeronPair<const Document, ComputedStylePropertyMap> map_;
  cppgc::Member<MapInDocument> next_;
};

ComputedStyleMaps::ComputedStyleMaps() = default;

ComputedStyleMaps::~ComputedStyleMaps() = default;

void ComputedStyleMaps::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(first_);
}

ComputedStylePropertyMap* ComputedStyleMaps::MapOf(Element& element) {
  const Document& document = element.GetDocument();
  if (const MapInDocument* const found = Find(document)) {
    return found->map();
  }
  auto* const map =
      bindings::MakeGarbageCollected<ComputedStylePropertyMap>(element);
  Add(document, *map);
  return map;
}

void ComputedStyleMaps::DidMoveToNewDocument(const Document& old_document,
                                             const Document& new_document) {
  const void* const old_page = PageOf(old_document);
  if (!old_page || old_page == PageOf(new_document)) {
    return;
  }
  const MapInDocument* const found = Find(old_document);
  if (!found) {
    return;
  }
  ComputedStylePropertyMap* const map = found->map();
  Remove(*found);
  if (!Find(new_document)) {
    Add(new_document, *map);
  }
}

ComputedStyleMaps::MapInDocument* ComputedStyleMaps::Find(
    const Document& document) {
  MapInDocument* found = nullptr;
  MapInDocument* previous = nullptr;
  for (MapInDocument* entry = first_.Get(); entry; entry = entry->next()) {
    if (!entry->document()) {
      if (previous) {
        previous->set_next(entry->next());
      } else {
        first_ = entry->next();
      }
      continue;
    }
    if (entry->document() == &document) {
      found = entry;
    }
    previous = entry;
  }
  return found;
}

void ComputedStyleMaps::Add(const Document& document,
                            ComputedStylePropertyMap& map) {
  first_ = bindings::MakeGarbageCollected<MapInDocument>(document, map,
                                                         first_.Get());
}

void ComputedStyleMaps::Remove(const MapInDocument& entry) {
  if (first_.Get() == &entry) {
    first_ = entry.next();
    return;
  }
  for (MapInDocument* previous = first_.Get(); previous;
       previous = previous->next()) {
    if (previous->next() == &entry) {
      previous->set_next(entry.next());
      return;
    }
  }
}

}  // namespace mitto
