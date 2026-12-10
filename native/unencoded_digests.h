// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The digests that a response's Unencoded-Digest line asserts of its body,
// once decoded, as Chrome's network service parses them for Blink to check: a
// structured-field dictionary whose keys "sha-256" and "sha-512" each hold a
// byte sequence of that hash's size. Other keys, and values of another kind or
// size, are left out, and a value that is no dictionary asserts nothing.
//
// Upstream: services/network/public/cpp/unencoded_digests.cc

#ifndef MITTO_UNENCODED_DIGESTS_H_
#define MITTO_UNENCODED_DIGESTS_H_

#include <optional>
#include <string>
#include <vector>

#include "mitto/page_messages.h"

namespace mitto {

// ParseUnencodedDigestsFromHeaders(), of the value that the response's
// Unencoded-Digest lines join to, as GetNormalizedHeader() joins them.
std::vector<PageUnencodedDigest> ParseUnencodedDigests(
    const std::optional<std::string>& value);

}  // namespace mitto

#endif  // MITTO_UNENCODED_DIGESTS_H_
