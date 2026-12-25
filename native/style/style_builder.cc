// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2018 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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

#include "mitto/style/style_builder.h"

#include <string_view>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/style_builder_table.h"

namespace mitto {

namespace {

enum class Choice { kInitial, kInherited, kValue };

// What the CSS-wide keyword `value`, or a value of the property's own, asks
// for.
Choice ChoiceOf(const CssPropertyRef& property,
                const CssValue& value,
                StyleResolverState& state) {
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
  if (!keyword) {
    return Choice::kValue;
  }
  const bool is_inherited = property.IsInherited() || state.is_for_highlight();
  switch (keyword->value_id()) {
    case CssValueId::kInitial:
      return Choice::kInitial;
    case CssValueId::kInherit:
      if (!is_inherited) {
        state.builder().SetHasExplicitInheritance();
        state.parent_style().SetChildHasExplicitInheritance();
      }
      return Choice::kInherited;
    case CssValueId::kUnset:
      return is_inherited ? Choice::kInherited : Choice::kInitial;
    default:
      NOTREACHED() << "The cascade has replaced every other keyword.";
  }
}

void ApplyCustomProperty(std::u16string_view name,
                         const CssValue& value,
                         Choice choice,
                         StyleResolverState& state) {
  const CssVariableData* data = nullptr;
  switch (choice) {
    case Choice::kInitial:
      break;
    case Choice::kInherited:
      data = state.parent_style().GetVariableData(name);
      break;
    case Choice::kValue:
      if (!DynamicTo<CssInvalidVariableValue>(&value)) {
        data = &To<CssUnparsedDeclarationValue>(value).VariableData();
      }
      break;
  }
  if (choice != Choice::kInherited) {
    state.builder().SetHasVariableDeclaration();
  }
  state.builder().SetVariableData(name, base::WrapRefCounted(data),
                                  /*is_inherited_property=*/true);
}

}  // namespace

void ApplyProperty(const CssPropertyRef& property,
                   const CssValue& value,
                   StyleResolverState& state) {
  DCHECK(!(property.Flags() &
           (CssProperty::kShorthand | CssProperty::kSurrogate)));
  const Choice choice = ChoiceOf(property, value, state);
  if (property.IsCustomProperty()) {
    ApplyCustomProperty(property.custom_property_name(), value, choice, state);
    return;
  }
  switch (choice) {
    case Choice::kInitial:
      ApplyInitial(property.id(), state);
      return;
    case Choice::kInherited:
      ApplyInherit(property.id(), state);
      return;
    case Choice::kValue:
      if (property.id() == CssPropertyId::kInteractivity) {
        state.SetInteractivityIsInherited(false);
      }
      ApplyValue(property.id(), state, value);
      return;
  }
}

bool ApplyParentValueIfZoomChanged(CssPropertyId property_id,
                                   StyleResolverState& state) {
  // As Document::StandardizedBrowserZoomEnabled() has it.
  const bindings::RuntimeFeatureSet& features = state.features();
  if (!features.IsEnabled(bindings::RuntimeFeature::kStandardizedBrowserZoom) ||
      features.IsEnabled(
          bindings::RuntimeFeature::kStandardizedBrowserZoomOptOut) ||
      state.parent_style().EffectiveZoom() == state.builder().EffectiveZoom()) {
    return false;
  }
  // The computed value is the parent's length unzoomed by the parent's zoom,
  // which applying it zooms by the element's.
  const scoped_refptr<const CssValue> parent_value = ComputedValue(
      property_id, state.parent_style(), CssValuePhase::kComputedValue);
  CHECK(parent_value);
  ApplyValue(property_id, state, *parent_value);
  return true;
}

}  // namespace mitto
