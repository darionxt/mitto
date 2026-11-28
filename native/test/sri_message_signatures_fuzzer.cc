// Feeds any bytes to the code that reads a response's message signatures and
// its Unencoded-Digest line, and checks the signatures over the request that
// the response answers. They come from a server, in a response's lines.
//
// The first byte says whether the request expects a key, and the rest are the
// response's lines, which //net parses first.

#include "mitto/sri_message_signatures.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/page_messages.h"
#include "mitto/unencoded_digests.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "url/gurl.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size == 0) {
    return 0;
  }
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  const std::string input =
      UNSAFE_BUFFERS(std::string(reinterpret_cast<const char*>(data), size));
  const bool expects_key = input[0] & 1;
  const scoped_refptr<net::HttpResponseHeaders> headers =
      net::HttpResponseHeaders::TryToCreate(std::string_view(input).substr(1));
  if (!headers) {
    return 0;
  }
  // Only what the profile allows is kept.
  for (const mitto::SriMessageSignature& signature :
       mitto::ParseSriMessageSignatures(*headers)) {
    CHECK_EQ(signature.signature.size(), 64u);
    CHECK(signature.keyid);
    CHECK_EQ(signature.keyid->size(), 32u);
    CHECK(signature.tag == "ed25519-integrity" || signature.tag == "sri");
    CHECK(std::ranges::any_of(signature.components, [](const auto& component) {
      return component.name == "unencoded-digest";
    }));
  }
  for (const mitto::PageUnencodedDigest& digest : mitto::ParseUnencodedDigests(
           headers->GetNormalizedHeader("Unencoded-Digest"))) {
    CHECK_EQ(
        digest.digest.size(),
        digest.algorithm == mitto::PageDigestAlgorithm::kSha256 ? 32u : 64u);
  }
  net::HttpRequestHeaders request_headers;
  request_headers.SetHeader("Accept", "*/*");
  request_headers.SetHeader("Sec-Fetch-Mode", "cors");
  // The key that signed the seeds, so that a signature that verifies reaches
  // the check of the digests after it.
  std::vector<std::vector<uint8_t>> keys;
  if (expects_key) {
    keys.push_back({0x8a, 0x88, 0xe3, 0xdd, 0x74, 0x09, 0xf1, 0x95,
                    0xfd, 0x52, 0xdb, 0x2d, 0x3c, 0xba, 0x5d, 0x72,
                    0xca, 0x67, 0x09, 0xbf, 0x1d, 0x94, 0x12, 0x1b,
                    0xf3, 0x74, 0x88, 0x01, 0xb4, 0x0f, 0x6f, 0x5c});
  }
  std::ignore = mitto::IsBlockedBySriMessageSignature(
      GURL("https://example.test:8443/a/b?q=1&r=2"), "GET", request_headers,
      headers.get(), keys);
  return 0;
}
