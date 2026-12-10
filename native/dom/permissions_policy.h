// Copyright 2017 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2023 The Chromium Authors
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
// Permissions Policy's PermissionsPolicy, document.featurePolicy and
// iframe.featurePolicy: the policy-controlled features of the Page's
// runtime-enabled features, in the order of Blink's hash map of their names,
// each allowed as its document's permissions policy allows it, but "unload",
// which the Persona's variations seed may deprecate for the document's host.
//
// Upstream: third_party/blink/renderer/core/permissions_policy/dom_feature_policy.cc
// Upstream: third_party/blink/renderer/core/permissions_policy/permissions_policy_parser.cc
// Upstream: third_party/blink/renderer/build/scripts/templates/policy_helper.cc.tmpl
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h
// Upstream: services/network/public/cpp/permissions_policy/permissions_policy.cc
// Upstream: services/network/public/cpp/permissions_policy/permissions_policy_features.cc
// Upstream: services/network/public/cpp/permissions_policy/permissions_policy_features_internal.cc
// Upstream: services/network/public/cpp/permissions_policy/permissions_policy_features.json5

#ifndef MITTO_DOM_PERMISSIONS_POLICY_H_
#define MITTO_DOM_PERMISSIONS_POLICY_H_

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/permissions_policy_state.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Window;

class PermissionsPolicy final : public bindings::ScriptWrappable {
 public:
  // document.featurePolicy, DocumentPolicy, which says what the window's
  // document has now.
  static PermissionsPolicy* Create(Window& window);
  // iframe.featurePolicy of an iframe in a document of `window`, IFramePolicy,
  // which says what a document at its URL would have.
  static PermissionsPolicy* Create(
      Window& window,
      std::unique_ptr<PermissionsPolicyState> state);

  PermissionsPolicy(Window& window,
                    std::unique_ptr<PermissionsPolicyState> state);
  ~PermissionsPolicy() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // IFramePolicy::UpdateContainerPolicy().
  void SetFrameState(std::unique_ptr<PermissionsPolicyState> state) {
    frame_state_ = std::move(state);
  }

  // The members of the interface.
  bool AllowsFeature(const std::u16string& feature,
                     const std::optional<std::u16string>& origin);
  std::vector<std::u16string> Features() const;
  std::vector<std::u16string> AllowedFeatures() const;
  std::vector<std::u16string> GetAllowlistForFeature(
      const std::u16string& feature);

 private:
  const PermissionsPolicyState& State() const;
  // The feature that a page names, if a page can see it; the console says if
  // not.
  const PolicyFeature* FindOrWarn(const std::u16string& name);
  void Warn(std::string message);

  const cppgc::Member<Window> window_;
  // An iframe's.
  std::unique_ptr<PermissionsPolicyState> frame_state_;
  // What a page sees of the window's name map, in its order.
  std::vector<const PolicyFeature*> available_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERMISSIONS_POLICY_H_
