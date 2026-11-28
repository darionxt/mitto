// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTTP message signatures of a response, as Chrome's network service holds
// every response to them for Signature-based Subresource Integrity: the
// Accept-Signature line of a request whose integrity metadata names Ed25519
// public keys, and the check of each final response's Signature and
// Signature-Input lines (RFC 9421), which fails the request with
// ERR_BLOCKED_BY_RESPONSE when a signature that the profile allows does not
// verify, or when the request expects keys and no signature was made with one
// of them.
//
// Upstream: services/network/public/cpp/sri_message_signatures.h
// Upstream: services/network/public/cpp/sri_message_signatures.cc

#ifndef MITTO_SRI_MESSAGE_SIGNATURES_H_
#define MITTO_SRI_MESSAGE_SIGNATURES_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

class GURL;

namespace net {
class HttpRequestHeaders;
class HttpResponseHeaders;
class URLRequest;
}  // namespace net

namespace mitto {

// The name of the line that MaybeSetAcceptSignatureHeader() writes, which
// Chrome's network service adds after the CORS checks have looked at the
// request's lines, so that none of them counts it.
inline constexpr std::string_view kAcceptSignatureHeader = "accept-signature";

// network::mojom::SRIMessageSignatureComponent: a covered component of a
// signature, and the parameters that it may have.
struct SriMessageSignatureComponent {
  enum class ParameterType {
    kName,
    kRequest,
    kStrictStructuredFieldSerialization,
    kBinaryRepresentation,
  };
  struct Parameter {
    ParameterType type;
    // A name's value, which only @query-param has.
    std::optional<std::string> value;
  };

  SriMessageSignatureComponent();
  SriMessageSignatureComponent(const SriMessageSignatureComponent&);
  SriMessageSignatureComponent& operator=(const SriMessageSignatureComponent&);
  ~SriMessageSignatureComponent();

  std::string name;
  std::vector<Parameter> params;
};

// network::mojom::SRIMessageSignature: one signature of the Signature line,
// with what its entry of the Signature-Input line says of it.
struct SriMessageSignature {
  SriMessageSignature();
  SriMessageSignature(const SriMessageSignature&);
  SriMessageSignature& operator=(const SriMessageSignature&);
  ~SriMessageSignature();

  std::string label;
  std::vector<uint8_t> signature;
  std::vector<SriMessageSignatureComponent> components;
  std::optional<int64_t> created;
  std::optional<int64_t> expires;
  std::optional<std::vector<uint8_t>> keyid;
  std::optional<std::string> nonce;
  std::optional<std::string> tag;
  // The @signature-params component of the signature base, with the
  // parameters in the order that they came.
  std::string serialized_signature_params;
};

// ParseSRIMessageSignaturesFromHeaders(): the signatures of `headers` that the
// profile allows. The issues that Chrome gives DevTools are left out.
std::vector<SriMessageSignature> ParseSriMessageSignatures(
    const net::HttpResponseHeaders& headers);

// MaybeBlockResponseForSRIMessageSignature(): whether the final response of a
// request for `url` with `method` and the lines `request_headers`, whose
// header lines are `headers`, or null for none, is blocked: one of its
// signatures does not verify, or the request expects keys and none signed it,
// or it asserts no digest of its body.
bool IsBlockedBySriMessageSignature(
    const GURL& url,
    std::string_view method,
    const net::HttpRequestHeaders& request_headers,
    const net::HttpResponseHeaders* headers,
    const std::vector<std::vector<uint8_t>>& expected_public_keys);

// MaybeSetAcceptSignatureHeader(): an Accept-Signature line that asks for a
// signature of the response's Unencoded-Digest with each expected key of 32
// bytes, after the request's lines, or none if no key is of that size.
void MaybeSetAcceptSignatureHeader(
    net::URLRequest& request,
    const std::vector<std::vector<uint8_t>>& expected_public_keys);

}  // namespace mitto

#endif  // MITTO_SRI_MESSAGE_SIGNATURES_H_
