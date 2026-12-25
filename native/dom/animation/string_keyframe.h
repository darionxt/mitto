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
//
// A keyframe whose values are what a page or a style sheet wrote.
//
// Upstream: third_party/blink/renderer/core/animation/string_keyframe.h
// Upstream: third_party/blink/renderer/core/animation/string_keyframe.cc
// Upstream: third_party/blink/renderer/core/animation/property_handle.cc
// Upstream: third_party/blink/renderer/core/css/css_keyframe_shorthand_value.cc
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_DOM_ANIMATION_STRING_KEYFRAME_H_
#define MITTO_DOM_ANIMATION_STRING_KEYFRAME_H_

#include <stddef.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class StringKeyframe final : public Keyframe {
 public:
  StringKeyframe();
  ~StringKeyframe() override;

  // Sets `property`, which may be a shorthand or a custom property but is one
  // that an animation can set, to what `value` is. Nothing changes if that does
  // not parse, and this returns false.
  bool SetPropertyValue(const CssPropertyName& property,
                        std::u16string_view value,
                        const CssParserContext& context);

  // How the text of the element runs, which says what margin-inline-start and
  // its like are. It is horizontal and left to right to begin with.
  void SetLogicalPropertyResolutionContext(
      WritingDirectionMode writing_direction);

  // Keyframe:
  std::vector<CssPropertyName> Properties() const override;
  std::unique_ptr<Keyframe> Clone() const override;
  void AddScriptMembers(v8::Isolate* isolate,
                        ScriptMembers& members) const override;

 private:
  // A property as it was set.
  struct Input {
    explicit Input(CssPropertyName property);
    Input(const Input&);
    Input(Input&&);
    Input& operator=(const Input&);
    Input& operator=(Input&&);
    ~Input();

    std::u16string CssText(const bindings::RuntimeFeatureSet& features) const;
    bool IsShorthand() const { return !!longhands; }

    CssPropertyName name;
    // Null for a shorthand, which has `longhands` in its place.
    scoped_refptr<const CssValue> value;
    scoped_refptr<const CssPropertyValueSet> longhands;
    // Whether it is named by the flow's directions, or a shorthand of such.
    bool is_logical = false;
  };

  // The properties in the order that a WTF HashMap keeps them in, by their
  // PropertyHandles, as getKeyframes() lists them.
  class InputMap {
   public:
    InputMap();
    InputMap(const InputMap&);
    InputMap& operator=(const InputMap&) = delete;
    ~InputMap();

    void Set(Input input);
    std::vector<const Input*> InOrder() const;

   private:
    using Buckets = std::vector<std::optional<Input>>;

    // The one that has `name`, or else that it goes in.
    static std::optional<Input>& BucketFor(Buckets& buckets,
                                           const CssPropertyName& name);

    // Of a power of two.
    Buckets buckets_;
    size_t size_ = 0;
  };

  StringKeyframe(const StringKeyframe&);

  // Whether `a` gives way to `b` where both set the same longhand.
  static bool HasLowerPriority(const Input* a, const Input* b);

  // Every longhand that the keyframe sets, by its physical name.
  const CssPropertyValueSet& PropertyValues() const;

  InputMap inputs_;
  WritingDirectionMode writing_direction_{WritingMode::kHorizontalTb,
                                          TextDirection::kLtr};
  // Null until PropertyValues() makes it.
  mutable scoped_refptr<const CssPropertyValueSet> property_values_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_STRING_KEYFRAME_H_
