// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/unencoded_digests.h"

#include "net/http/structured_headers.h"

namespace mitto {

std::vector<PageUnencodedDigest> ParseUnencodedDigests(
    const std::optional<std::string>& value) {
  std::vector<PageUnencodedDigest> digests;
  if (!value) {
    return digests;
  }
  const std::optional<net::structured_headers::Dictionary> dictionary =
      net::structured_headers::ParseDictionary(*value);
  if (!dictionary) {
    return digests;
  }
  for (const auto& [key, member] : *dictionary) {
    PageUnencodedDigest digest;
    size_t size = 0;
    if (key == "sha-256") {
      digest.algorithm = PageDigestAlgorithm::kSha256;
      size = 32;
    } else if (key == "sha-512") {
      digest.algorithm = PageDigestAlgorithm::kSha512;
      size = 64;
    } else {
      continue;
    }
    const std::string* bytes = nullptr;
    if (const net::structured_headers::ParameterizedItem* item =
            member.GetIfItem()) {
      bytes = item->item.GetIfByteSequence();
    }
    if (!bytes || bytes->size() != size) {
      continue;
    }
    digest.digest = *bytes;
    digests.push_back(std::move(digest));
  }
  return digests;
}

}  // namespace mitto
