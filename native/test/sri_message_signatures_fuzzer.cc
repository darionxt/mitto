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
  std::vector<std::vector<uint8_t>> keys;
  if (expects_key) {
    keys.emplace_back(32, 0x2a);
  }
  std::ignore = mitto::IsBlockedBySriMessageSignature(
      GURL("https://example.test:8443/a/b?q=1&r=2"), "GET", request_headers,
      headers.get(), keys);
  return 0;
}
