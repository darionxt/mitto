// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Ported from the file of the same name, with mojom's structs as plain ones
// and DevTools' issues left out.
//
// Upstream: services/network/public/cpp/sri_message_signatures.cc

#include "mitto/sri_message_signatures.h"

#include <algorithm>
#include <array>

#include "base/base64.h"
#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "mitto/unencoded_digests.h"
#include "net/base/url_util.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "net/http/structured_headers.h"
#include "net/url_request/url_request.h"
#include "third_party/boringssl/src/include/openssl/curve25519.h"
#include "url/gurl.h"

namespace mitto {

namespace {

using ParameterType = SriMessageSignatureComponent::ParameterType;

constexpr size_t kEd25519KeyLength = 32;
constexpr size_t kEd25519SigLength = 64;
// The longest signature base that a signature is checked over. A component may
// come more than once, each time with its whole value, so a base could be far
// larger than a response's lines, where Chrome would build it whole. One past
// this fails its check, as nothing that signs a response makes one so long.
constexpr size_t kMaxSignatureBaseSize = 1024 * 1024;

constexpr std::array<std::string_view, 8u> kDerivedComponents = {
    "@authority", "@query-param", "@query",  "@method",
    "@path",      "@scheme",      "@status", "@target-uri",
};

ParameterType ParamNameToType(std::string_view name) {
  if (name == "name") {
    return ParameterType::kName;
  }
  if (name == "req") {
    return ParameterType::kRequest;
  }
  if (name == "sf") {
    return ParameterType::kStrictStructuredFieldSerialization;
  }
  if (name == "bs") {
    return ParameterType::kBinaryRepresentation;
  }
  NOTREACHED();
}

// GetNormalizedHeader(), which asserts in a checked build that no
// non-coalescing line, such as Date, is asked for, of any line: each value,
// joined with ", ".
std::optional<std::string> NormalizedHeader(
    const net::HttpResponseHeaders& headers,
    std::string_view name) {
  if (!net::HttpUtil::IsNonCoalescingHeader(name)) {
    return headers.GetNormalizedHeader(name);
  }
  std::optional<std::string> joined;
  size_t iter = 0;
  while (const std::optional<std::string_view> value =
             headers.EnumerateHeader(&iter, name)) {
    if (joined) {
      joined->append(", ");
    } else {
      joined.emplace();
    }
    joined->append(*value);
  }
  return joined;
}

bool HasParameter(const SriMessageSignatureComponent& component,
                  ParameterType type) {
  return std::ranges::any_of(component.params, [type](const auto& param) {
    return param.type == type;
  });
}

bool ItemHasBooleanParam(const net::structured_headers::ParameterizedItem& item,
                         std::string_view name) {
  for (const auto& [key, value] : item.params) {
    if (key != name) {
      continue;
    }
    if (const bool* v = value.GetIfBoolean(); v && *v) {
      return true;
    }
  }
  return false;
}

bool ItemHasStringParam(const net::structured_headers::ParameterizedItem& item,
                        std::string_view name) {
  for (const auto& [key, value] : item.params) {
    if (key == name && value.is_string()) {
      return true;
    }
  }
  return false;
}

std::optional<SriMessageSignatureComponent> ParseComponent(
    const net::structured_headers::ParameterizedItem& component) {
  const std::string* name = component.item.GetIfString();
  if (!name) {
    return std::nullopt;
  }
  SriMessageSignatureComponent result;
  result.name = *name;
  if (*name == "unencoded-digest") {
    // A single `sf` parameter, which is true.
    if (!ItemHasBooleanParam(component, "sf") ||
        component.params.size() != 1u) {
      return std::nullopt;
    }
    result.params.push_back(
        {ParameterType::kStrictStructuredFieldSerialization, std::nullopt});
    return result;
  }
  if (!name->starts_with('@') && net::HttpUtil::IsValidHeaderName(*name) &&
      *name == base::ToLowerASCII(*name)) {
    // Any other header may have `req` and `bs`.
    for (const auto& [key, value] : component.params) {
      if (const bool* v = value.GetIfBoolean();
          v && *v && (key == "req" || key == "bs")) {
        result.params.push_back({ParamNameToType(key), std::nullopt});
      } else {
        return std::nullopt;
      }
    }
    return result;
  }
  if (std::ranges::contains(kDerivedComponents, *name)) {
    // @status comes from the response, and has no parameter.
    if (*name == "@status") {
      if (!component.params.empty()) {
        return std::nullopt;
      }
      return result;
    }
    // @query-param has a string `name` and `req`, and nothing else.
    if (*name == "@query-param") {
      if (!ItemHasStringParam(component, "name") ||
          !ItemHasBooleanParam(component, "req") ||
          component.params.size() != 2u) {
        return std::nullopt;
      }
      for (const auto& [key, value] : component.params) {
        const std::string* string = value.GetIfString();
        result.params.push_back(
            {ParamNameToType(key),
             string ? std::make_optional(*string) : std::nullopt});
      }
      return result;
    }
    // Every other derived component has a single `req`, which is true.
    if (!ItemHasBooleanParam(component, "req") ||
        component.params.size() != 1u) {
      return std::nullopt;
    }
    result.params.push_back({ParameterType::kRequest, std::nullopt});
    return result;
  }
  return std::nullopt;
}

std::optional<std::string> SerializeByteSequence(std::string_view input) {
  return net::structured_headers::SerializeItem(
      net::structured_headers::ItemView(
          net::structured_headers::ItemView::byte_sequence, input));
}

// Each parameter as an Item, since net::structured_headers serializes no list
// of parameters outside a parameterized item.
std::string SerializeParams(const net::structured_headers::Parameters& params) {
  std::string out;
  for (const auto& [name, value] : params) {
    base::StrAppend(&out, {";", name});
    // A true boolean is its name alone (RFC 9651, 3.1.2).
    if (const bool* v = value.GetIfBoolean(); v && *v) {
      continue;
    }
    const std::optional<std::string> item =
        net::structured_headers::SerializeItem(value);
    DCHECK(item.has_value());
    base::StrAppend(&out, {"=", item.value_or("")});
  }
  return out;
}

std::string SerializeComponentParams(
    const std::vector<SriMessageSignatureComponent::Parameter>& params) {
  std::string out;
  for (const SriMessageSignatureComponent::Parameter& param : params) {
    out += ';';
    switch (param.type) {
      case ParameterType::kName:
        DCHECK(param.value.has_value());
        base::StrAppend(&out, {"name=\"", param.value.value_or(""), "\""});
        break;
      case ParameterType::kRequest:
        out += "req";
        break;
      case ParameterType::kStrictStructuredFieldSerialization:
        out += "sf";
        break;
      case ParameterType::kBinaryRepresentation:
        out += "bs";
        break;
    }
  }
  return out;
}

// An inner list as RFC 9421, 2.3, serializes the covered components, in the
// order that they came.
std::string SerializeInnerList(
    const std::vector<net::structured_headers::ParameterizedItem>& list) {
  std::string out = "(";
  for (const char* separator = ""; const auto& component : list) {
    const std::string* name = component.item.GetIfString();
    DCHECK(name);
    base::StrAppend(&out, {separator, "\"", name ? *name : std::string(), "\"",
                           SerializeParams(component.params)});
    separator = " ";
  }
  out += ')';
  return out;
}

// The @signature-params component of RFC 9421, 2.5, step 3, with the
// parameters in the order that they came.
std::string SerializeSignatureParams(
    const std::vector<net::structured_headers::ParameterizedItem>& inner_list,
    const net::structured_headers::Parameters& params) {
  return base::StrCat(
      {"\"@signature-params\": ", SerializeInnerList(inner_list),
       SerializeParams(params)});
}

std::string SerializeDerivedComponent(
    const GURL& request_url,
    std::string_view request_method,
    int response_status_code,
    const SriMessageSignatureComponent& component) {
  DCHECK(std::ranges::contains(kDerivedComponents, component.name));
  if (component.name == "@authority") {
    if (request_url.has_port()) {
      return base::StrCat({request_url.host(), ":", request_url.port()});
    }
    return request_url.GetHost();
  }
  if (component.name == "@query") {
    return base::StrCat({"?", request_url.GetQuery()});
  }
  if (component.name == "@query-param") {
    const auto name = std::ranges::find_if(
        component.params,
        [](const auto& param) { return param.type == ParameterType::kName; });
    DCHECK(name != component.params.end() && name->value.has_value());
    std::string value;
    if (name != component.params.end() && name->value &&
        net::GetValueForKeyInQuery(request_url, *name->value, &value)) {
      return base::EscapeAllExceptUnreserved(value);
    }
    return std::string();
  }
  if (component.name == "@method") {
    return std::string(request_method);
  }
  if (component.name == "@path") {
    return request_url.GetPath();
  }
  if (component.name == "@scheme") {
    return request_url.GetScheme();
  }
  if (component.name == "@status") {
    return base::NumberToString(response_status_code);
  }
  if (component.name == "@target-uri") {
    // Without its fragment, user and password, as a referrer.
    return request_url.GetAsReferrer().spec();
  }
  NOTREACHED();
}

const std::string* GetSignatureValue(
    const net::structured_headers::ParameterizedMember& entry) {
  const net::structured_headers::ParameterizedItem* item = entry.GetIfItem();
  // An unparameterized byte sequence of an Ed25519 signature's size.
  const std::string* signature =
      item ? item->item.GetIfByteSequence() : nullptr;
  if (!signature || !item->params.empty() ||
      signature->size() != kEd25519SigLength) {
    return nullptr;
  }
  return signature;
}

bool MatchExpectedPublicKeys(
    const std::vector<SriMessageSignature>& signatures,
    const std::vector<std::vector<uint8_t>>& expected_public_keys) {
  if (expected_public_keys.empty()) {
    return true;
  }
  for (const std::vector<uint8_t>& key : expected_public_keys) {
    for (const SriMessageSignature& signature : signatures) {
      if (signature.keyid && *signature.keyid == key) {
        return true;
      }
    }
  }
  return false;
}

// ConstructSignatureBaseImpl() of RFC 9421, 2.5, or none for a component
// whose value it cannot give.
std::optional<std::string> ConstructSignatureBase(
    const SriMessageSignature& signature,
    const GURL& request_url,
    std::string_view request_method,
    const net::HttpRequestHeaders& request_headers,
    const net::HttpResponseHeaders& headers) {
  std::string base;
  for (const SriMessageSignatureComponent& component : signature.components) {
    base::StrAppend(&base, {"\"", component.name, "\"",
                            SerializeComponentParams(component.params), ": "});
    std::optional<std::string> value;
    if (component.name.starts_with('@')) {
      if (!std::ranges::contains(kDerivedComponents, component.name)) {
        return std::nullopt;
      }
      value = SerializeDerivedComponent(request_url, request_method,
                                        headers.response_code(), component);
    } else {
      // From the request or the response, as it says.
      const std::optional<std::string> line =
          HasParameter(component, ParameterType::kRequest)
              ? request_headers.GetHeader(component.name)
              : NormalizedHeader(headers, component.name);
      if (!line) {
        return std::nullopt;
      }
      if (HasParameter(component, ParameterType::kBinaryRepresentation)) {
        value = SerializeByteSequence(*line);
      } else if (HasParameter(
                     component,
                     ParameterType::kStrictStructuredFieldSerialization)) {
        // Only Unencoded-Digest, a dictionary, is serialized strictly.
        if (component.name != "unencoded-digest") {
          return std::nullopt;
        }
        const std::optional<net::structured_headers::Dictionary> dictionary =
            net::structured_headers::ParseDictionary(*line);
        if (!dictionary) {
          return std::nullopt;
        }
        value = net::structured_headers::SerializeDictionary(*dictionary);
      } else {
        value = *line;
      }
    }
    if (!value || base.size() + value->size() + 1 > kMaxSignatureBaseSize) {
      return std::nullopt;
    }
    base::StrAppend(&base, {*value, "\n"});
  }
  if (base.size() + signature.serialized_signature_params.size() >
      kMaxSignatureBaseSize) {
    return std::nullopt;
  }
  // A covered line may hold bytes that are not ASCII, which Chrome checks only
  // in a checked build, and verifies as they are.
  base += signature.serialized_signature_params;
  return base;
}

// ValidateSRIMessageSignaturesOverHeadersImpl(): whether every signature is
// unexpired and verifies over its signature base with the key it names.
bool ValidateSignatures(const std::vector<SriMessageSignature>& signatures,
                        const GURL& request_url,
                        std::string_view request_method,
                        const net::HttpRequestHeaders& request_headers,
                        const net::HttpResponseHeaders& headers) {
  for (const SriMessageSignature& signature : signatures) {
    if (signature.expires &&
        *signature.expires <
            base::Time::Now().InMillisecondsSinceUnixEpoch() / 1000) {
      return false;
    }
    const std::optional<std::string> base = ConstructSignatureBase(
        signature, request_url, request_method, request_headers, headers);
    if (!base) {
      return false;
    }
    const std::vector<uint8_t> public_key =
        signature.keyid.value_or(std::vector<uint8_t>());
    if (public_key.size() != kEd25519KeyLength ||
        signature.signature.size() != kEd25519SigLength) {
      return false;
    }
    if (!ED25519_verify(reinterpret_cast<const uint8_t*>(base->data()),
                        base->size(), signature.signature.data(),
                        public_key.data())) {
      return false;
    }
  }
  return true;
}

}  // namespace

SriMessageSignatureComponent::SriMessageSignatureComponent() = default;
SriMessageSignatureComponent::SriMessageSignatureComponent(
    const SriMessageSignatureComponent&) = default;
SriMessageSignatureComponent& SriMessageSignatureComponent::operator=(
    const SriMessageSignatureComponent&) = default;
SriMessageSignatureComponent::~SriMessageSignatureComponent() = default;

SriMessageSignature::SriMessageSignature() = default;
SriMessageSignature::SriMessageSignature(const SriMessageSignature&) = default;
SriMessageSignature& SriMessageSignature::operator=(
    const SriMessageSignature&) = default;
SriMessageSignature::~SriMessageSignature() = default;

std::vector<SriMessageSignature> ParseSriMessageSignatures(
    const net::HttpResponseHeaders& headers) {
  std::vector<SriMessageSignature> signatures;
  const std::string signature_header =
      headers.GetNormalizedHeader("Signature").value_or("");
  const std::string input_header =
      headers.GetNormalizedHeader("Signature-Input").value_or("");
  if (signature_header.empty() || input_header.empty()) {
    return signatures;
  }
  const std::optional<net::structured_headers::Dictionary>
      signature_dictionary =
          net::structured_headers::ParseDictionary(signature_header);
  const std::optional<net::structured_headers::Dictionary> input_dictionary =
      net::structured_headers::ParseDictionary(input_header);
  if (!signature_dictionary || !input_dictionary) {
    return signatures;
  }
  // Each entry of the Signature line, with its entry of the Signature-Input
  // line. One line may have entries that the other does not.
  for (const auto& [label, signature_value] : *signature_dictionary) {
    SriMessageSignature signature;
    signature.label = label;
    const std::string* value = GetSignatureValue(signature_value);
    if (!value) {
      continue;
    }
    signature.signature.assign(value->begin(), value->end());
    const auto input = input_dictionary->find(label);
    if (input == input_dictionary->end()) {
      continue;
    }
    const net::structured_headers::InnerList* input_entry =
        input->second.GetIfInnerList();
    if (!input_entry) {
      continue;
    }
    // One whose tag is not SRI's may be another scheme's, and is left alone.
    if (!std::ranges::any_of(input_entry->params, [](const auto& param) {
          const std::string* tag = param.second.GetIfString();
          return param.first == "tag" && tag &&
                 (*tag == "ed25519-integrity" || *tag == "sri");
        })) {
      continue;
    }
    // Any component that the profile does not allow skips the signature, and
    // so does one that does not cover unencoded-digest.
    bool valid = true;
    for (const auto& item : input_entry->items) {
      std::optional<SriMessageSignatureComponent> component =
          ParseComponent(item);
      if (!component) {
        valid = false;
        break;
      }
      signature.components.push_back(*std::move(component));
    }
    if (!valid || signature.components.empty() ||
        std::ranges::none_of(signature.components, [](const auto& component) {
          return component.name == "unencoded-digest";
        })) {
      continue;
    }
    // The parameters of the profile, and any others, which only the
    // @signature-params component holds.
    for (const auto& [key, param] : input_entry->params) {
      bool ok = true;
      if (key == "created") {
        if (const int64_t* v = param.GetIfInteger(); v && *v >= 0) {
          signature.created = *v;
        } else {
          ok = false;
        }
      } else if (key == "expires") {
        if (const int64_t* v = param.GetIfInteger(); v && *v >= 0) {
          signature.expires = *v;
        } else {
          ok = false;
        }
      } else if (key == "keyid") {
        if (const std::string* v = param.GetIfString()) {
          std::optional<std::vector<uint8_t>> decoded = base::Base64Decode(*v);
          if (!decoded || decoded->size() != kEd25519KeyLength) {
            valid = false;
            break;
          }
          signature.keyid = *std::move(decoded);
        } else {
          ok = false;
        }
      } else if (key == "nonce") {
        if (const std::string* v = param.GetIfString()) {
          signature.nonce = *v;
        } else {
          ok = false;
        }
      } else if (key == "tag") {
        if (const std::string* v = param.GetIfString();
            v && (*v == "ed25519-integrity" || *v == "sri")) {
          signature.tag = *v;
        } else {
          ok = false;
        }
      }
      // `alg` must not be there.
      if (!ok || key == "alg") {
        valid = false;
        break;
      }
    }
    if (!valid || !signature.keyid || !signature.tag) {
      continue;
    }
    signature.serialized_signature_params =
        SerializeSignatureParams(input_entry->items, input_entry->params);
    signatures.push_back(std::move(signature));
  }
  return signatures;
}

bool IsBlockedBySriMessageSignature(
    const GURL& url,
    std::string_view method,
    const net::HttpRequestHeaders& request_headers,
    const net::HttpResponseHeaders* headers,
    const std::vector<std::vector<uint8_t>>& expected_public_keys) {
  const bool integrity_required = !expected_public_keys.empty();
  // With no lines or no valid URL, only an expected key blocks.
  if (!headers || !url.is_valid()) {
    return integrity_required;
  }
  const std::vector<SriMessageSignature> signatures =
      ParseSriMessageSignatures(*headers);
  const bool passed =
      (signatures.empty() ||
       (!method.empty() && ValidateSignatures(signatures, url, method,
                                              request_headers, *headers))) &&
      MatchExpectedPublicKeys(signatures, expected_public_keys);
  if (!passed) {
    return true;
  }
  // Signatures that matched an expected key cover a digest of the body, which
  // the response must assert in a form that Blink can check.
  return integrity_required &&
         ParseUnencodedDigests(headers->GetNormalizedHeader("Unencoded-Digest"))
             .empty();
}

void MaybeSetAcceptSignatureHeader(
    net::URLRequest& request,
    const std::vector<std::vector<uint8_t>>& expected_public_keys) {
  // A dictionary of RFC 9421, 5.1, whose members are named sig0, sig1 and so
  // on, for the keys of an Ed25519 public key's size.
  std::string header;
  int counter = 0;
  for (const std::vector<uint8_t>& key : expected_public_keys) {
    if (key.size() != kEd25519KeyLength) {
      continue;
    }
    base::StrAppend(&header,
                    {counter ? ", " : "", "sig", base::NumberToString(counter),
                     "=(\"unencoded-digest\";sf);keyid=\"",
                     base::Base64Encode(key), "\";tag=\"ed25519-integrity\""});
    ++counter;
  }
  if (header.empty()) {
    return;
  }
  request.SetExtraRequestHeaderByName(kAcceptSignatureHeader, header,
                                      /*overwrite=*/true);
}

}  // namespace mitto
