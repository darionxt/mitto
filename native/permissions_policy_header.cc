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

#include "mitto/permissions_policy_header.h"

#include <stddef.h>

#include <algorithm>
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "net/http/structured_headers.h"

namespace mitto {

namespace {

constexpr size_t kMaxLength = 1 << 16;
// The most that the messages of a header hold, which repeat a feature's name
// for each of its items, so that a header never makes a message for the Page
// that is too large. What is past it is left out.
constexpr size_t kMaxMessagesLength = 1 << 20;

// A header's bytes are Latin-1, as Blink's strings of them.
std::string FromLatin1(std::string_view bytes) {
  std::u16string text;
  text.reserve(bytes.size());
  for (const char c : bytes) {
    text.push_back(static_cast<unsigned char>(c));
  }
  return base::UTF16ToUTF8(text);
}

// The same bytes as String::Ascii() gives them.
std::string ToAscii(std::string_view bytes) {
  std::string text(bytes);
  std::ranges::replace_if(
      text, [](char c) { return c && !base::IsAsciiPrintable(c) && c != 0x7f; },
      '?');
  return text;
}

// ParsePermissionsPolicyToIR().
PolicyNode ParsePermissionsPolicy(std::string_view policy) {
  PolicyNode node;
  size_t messages_length = 0;
  const auto warn = [&](std::initializer_list<std::string_view> pieces) {
    for (const std::string_view piece : pieces) {
      messages_length += piece.size();
    }
    if (messages_length <= kMaxMessagesLength) {
      node.messages.push_back({.text = base::StrCat(pieces)});
    }
  };
  if (policy.size() > kMaxLength) {
    node.messages.push_back(
        {true,
         base::StrCat({"Permissions policy declaration exceeds size limit(",
                       base::NumberToString(policy.size()), ">",
                       base::NumberToString(kMaxLength), ")"})});
    return node;
  }
  const std::optional<net::structured_headers::Dictionary> dictionary =
      net::structured_headers::ParseDictionary(FromLatin1(policy));
  if (!dictionary) {
    node.messages.push_back(
        {true,
         "Parse of permissions policy failed because of errors reported by "
         "structured header parser."});
    return node;
  }
  for (const auto& [feature, member] : *dictionary) {
    PolicyEntry entry{.feature = feature};
    const auto process_item = [&](const net::structured_headers::Item& item) {
      std::string token;
      if (const std::string* const value = item.GetIfToken()) {
        // The special keywords are tokens.
        if (*value != "*" && *value != "self") {
          warn({"Invalid allowlist item(", *value, ") for feature ",
                entry.feature,
                ". Allowlist item must be *, self or quoted url."});
          return;
        }
        token = *value == "*" ? *value : base::StrCat({"'", *value, "'"});
      } else if (const std::string* const text = item.GetIfString()) {
        token = *text;
      } else {
        warn({"Invalid allowlist item for feature ", entry.feature,
              ". Allowlist item must be *, self, or quoted url."});
        return;
      }
      if (!token.empty()) {
        entry.tokens.push_back(std::move(token));
      }
    };
    if (const net::structured_headers::ParameterizedItem* const single =
            member.GetIfItem()) {
      process_item(single->item);
    } else if (const net::structured_headers::InnerList* const list =
                   member.GetIfInnerList()) {
      for (const auto& one : list->items) {
        if (!one.params.empty()) {
          warn({"Feature ", entry.feature, "'s parameters are ignored."});
        }
        process_item(one.item);
      }
    }
    if (entry.tokens.empty()) {
      entry.tokens.push_back("'none'");
    }
    node.entries.push_back(std::move(entry));
  }
  return node;
}

}  // namespace

PermissionsPolicyHeaders ParsePermissionsPolicyHeaders(
    const std::optional<std::string>& feature_policy,
    const std::optional<std::string>& permissions_policy) {
  PermissionsPolicyHeaders headers;
  if (feature_policy) {
    headers.feature_policy =
        ParseFeaturePolicy(FromLatin1(*feature_policy), feature_policy->size(),
                           /*is_header=*/true);
  }
  if (permissions_policy) {
    headers.permissions_policy = ParsePermissionsPolicy(*permissions_policy);
  }
  return headers;
}

bool ExpectsNoLinkedResources(
    const std::optional<std::string>& document_policy) {
  const std::optional<net::structured_headers::Dictionary> dictionary =
      document_policy
          ? net::structured_headers::ParseDictionary(ToAscii(*document_policy))
          : std::nullopt;
  if (!dictionary) {
    return false;
  }
  const auto feature = dictionary->find("expect-no-linked-resources");
  const net::structured_headers::ParameterizedItem* const value =
      feature == dictionary->end() ? nullptr : feature->second.GetIfItem();
  const bool* const expects = value ? value->item.GetIfBoolean() : nullptr;
  // ParseFeature() drops a feature whose reports go to no token.
  return expects && *expects &&
         std::ranges::all_of(value->params, [](const auto& param) {
           return param.first != "report-to" || param.second.GetIfToken();
         });
}

}  // namespace mitto
