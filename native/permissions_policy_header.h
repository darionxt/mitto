// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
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
// A response's Permissions-Policy, Feature-Policy and Document-Policy headers,
// which Blink parses in the renderer and the library parses here, as it has
// //net's parser of structured headers and cross-origin isolation asks them.
//
// Upstream: third_party/blink/renderer/core/permissions_policy/permissions_policy_parser.cc
// Upstream: third_party/blink/renderer/core/permissions_policy/document_policy_parser.cc
// Upstream: third_party/blink/renderer/platform/wtf/text/wtf_string.cc

#ifndef MITTO_PERMISSIONS_POLICY_HEADER_H_
#define MITTO_PERMISSIONS_POLICY_HEADER_H_

#include <optional>
#include <string>

#include "mitto/policy_allowlist.h"

namespace mitto {

// Of the values of the headers, the lines of each joined.
PermissionsPolicyHeaders ParsePermissionsPolicyHeaders(
    const std::optional<std::string>& feature_policy,
    const std::optional<std::string>& permissions_policy);

// DocumentPolicyParser::Parse() of the header's value, its lines joined, for
// the one feature that a Page has: whether it says expect-no-linked-resources.
bool ExpectsNoLinkedResources(
    const std::optional<std::string>& document_policy);

}  // namespace mitto

#endif  // MITTO_PERMISSIONS_POLICY_HEADER_H_
