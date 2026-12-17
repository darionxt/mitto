// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
//               1999 Waldo Bastian (bastian@kde.org)
//               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
//               2001-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Smith (catfish.man@gmail.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2010 Daniel Bates (dbates@intudata.com)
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
// Copyright (C) 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the CSSOM changes of a rule. A rule does not change once it is parsed,
// so each function here gives another rule, which shares with the first one
// what stays as it was.
//
// Blink changes a rule in place, and copies the whole sheet first if other
// documents use it too.
//
// Upstream: third_party/blink/renderer/core/css/style_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_selector.cc
// Upstream: third_party/blink/renderer/core/css/css_selector_list.cc
// Upstream: third_party/blink/renderer/core/css/style_scope.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_counter_style.cc
// Upstream: third_party/blink/renderer/core/css/counter_style.cc

#ifndef MITTO_CSS_STYLE_RULE_CHANGES_H_
#define MITTO_CSS_STYLE_RULE_CHANGES_H_

#include <memory>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_value.h"
#include "mitto/css/media_query.h"
#include "mitto/css/style_rule.h"

namespace mitto {

// The rules in `rule`, a style rule or a group, and none for any other.
const StyleRuleList& ChildRulesOf(const StyleRuleBase& rule);

// `rule` with `child_rules` in place of those, or `rule` itself if it is of a
// type that holds none.
scoped_refptr<const StyleRuleBase> WithChildRules(const StyleRuleBase& rule,
                                                  StyleRuleList child_rules);

// What a rule's `style` shows: the declarations in the block of `rule`, which
// must be of a type that has some, or the descriptors of an @font-face rule.
const CssPropertyValueSet& DeclarationsOf(const StyleRuleBase& rule);

// `rule` with `declarations` in place of those.
scoped_refptr<const StyleRuleBase> WithDeclarations(
    const StyleRuleBase& rule,
    scoped_refptr<const CssPropertyValueSet> declarations);

// `rule` with other selectors, which the & in the rules nested in it then mean:
// https://drafts.csswg.org/css-nesting/#nest-selector
scoped_refptr<const StyleRule> WithSelectors(
    const StyleRule& rule,
    scoped_refptr<const CssSelectorList> selectors);

scoped_refptr<const StyleRuleImport> WithMediaQueries(
    const StyleRuleImport& rule,
    std::unique_ptr<const MediaQuerySet> media_queries);
scoped_refptr<const StyleRuleMedia> WithMediaQueries(
    const StyleRuleMedia& rule,
    std::unique_ptr<const MediaQuerySet> media_queries);

scoped_refptr<const StyleRulePage> WithSelector(const StyleRulePage& rule,
                                                CssPageSelector selector);

scoped_refptr<const StyleRuleKeyframe> WithKeys(
    const StyleRuleKeyframe& rule,
    std::vector<CssKeyframeOffset> keys);

scoped_refptr<const StyleRuleKeyframes> WithName(const StyleRuleKeyframes& rule,
                                                 std::u16string name);
scoped_refptr<const StyleRuleKeyframes> WithKeyframes(
    const StyleRuleKeyframes& rule,
    std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes);

scoped_refptr<const StyleRuleCounterStyle> WithName(
    const StyleRuleCounterStyle& rule,
    std::u16string name);
// `rule` with `value`, which is never null, for the descriptor `id`, or null
// if the value is what it has, or one that it cannot take: another algorithm,
// or symbols that its algorithm does not work with.
scoped_refptr<const StyleRuleCounterStyle> WithDescriptor(
    const StyleRuleCounterStyle& rule,
    CssPropertyId id,
    scoped_refptr<const CssValue> value);

scoped_refptr<const StyleRuleFontFeatureValues> WithFamilies(
    const StyleRuleFontFeatureValues& rule,
    std::vector<std::u16string> families);
scoped_refptr<const StyleRuleFontFeatureValues> WithAliases(
    const StyleRuleFontFeatureValues& rule,
    CssFontFeatureType type,
    CssFontFeatureAliases aliases);

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_RULE_CHANGES_H_
