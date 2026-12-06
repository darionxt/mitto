// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: services/network/public/cpp/content_security_policy/csp_source.cc

#include "mitto/csp_source.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "url/url_canon.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace mitto::network {

namespace {

bool HasHost(const CSPSource& source) {
  return !source.host.empty() || source.is_host_wildcard;
}

bool DecodePath(std::string_view path, std::string* output) {
  url::UrlEscapeDecoder unescaped(path, url::DecodeUrlMode::kUtf8OrIsomorphic);
  const std::u16string_view view = unescaped.view();
  return base::UTF16ToUTF8(view.data(), view.length(), output);
}

int DefaultPortForScheme(const std::string& scheme) {
  return url::DefaultPortForScheme(scheme);
}

// kNotMatching is the only one that does not match.
enum class PortMatchingResult {
  kNotMatching,
  kMatchingWildcard,
  kMatchingUpgrade,
  kMatchingExact
};
enum class SchemeMatchingResult {
  kNotMatching,
  kMatchingUpgrade,
  kMatchingExact
};

SchemeMatchingResult MatchScheme(const std::string& scheme_a,
                                 const std::string& scheme_b) {
  if (scheme_a == scheme_b) {
    return SchemeMatchingResult::kMatchingExact;
  }
  if ((scheme_a == url::kHttpScheme && scheme_b == url::kHttpsScheme) ||
      (scheme_a == url::kWsScheme && scheme_b == url::kWssScheme)) {
    return SchemeMatchingResult::kMatchingUpgrade;
  }
  return SchemeMatchingResult::kNotMatching;
}

SchemeMatchingResult SourceAllowScheme(const CSPSource& source,
                                       const GURL& url,
                                       const CSPSource& self_source) {
  // A source without a scheme, where the current origin is opaque, matches no
  // URL whatever its scheme.
  if (source.scheme.empty() && self_source.scheme.empty()) {
    return SchemeMatchingResult::kNotMatching;
  }
  const std::string& allowed_scheme =
      source.scheme.empty() ? self_source.scheme : source.scheme;
  return MatchScheme(allowed_scheme, url.GetScheme());
}

bool SourceAllowHost(const CSPSource& source, const std::string& host) {
  if (source.is_host_wildcard) {
    if (source.host.empty()) {
      return true;
    }
    return base::EndsWith(host, base::StrCat({".", source.host}));
  }
  return host == source.host;
}

bool SourceAllowHost(const CSPSource& source, const GURL& url) {
  // The host of a URL that is not standard counts as none, as Chrome has it
  // whether or not its non-special URLs parse their host.
  return SourceAllowHost(source, url.IsStandard() ? url.GetHost() : "");
}

PortMatchingResult SourceAllowPort(const CSPSource& source,
                                   int port,
                                   const std::string& scheme) {
  if (source.is_port_wildcard) {
    return PortMatchingResult::kMatchingWildcard;
  }

  if (source.port == port) {
    if (source.port == url::PORT_UNSPECIFIED) {
      return PortMatchingResult::kMatchingWildcard;
    }
    return PortMatchingResult::kMatchingExact;
  }

  if (source.port == url::PORT_UNSPECIFIED &&
      DefaultPortForScheme(scheme) == port) {
    return PortMatchingResult::kMatchingWildcard;
  }

  if (port == url::PORT_UNSPECIFIED &&
      source.port == DefaultPortForScheme(scheme)) {
    return PortMatchingResult::kMatchingWildcard;
  }

  int source_port = source.port;
  if (source_port == url::PORT_UNSPECIFIED) {
    source_port = DefaultPortForScheme(source.scheme);
  }
  if (port == url::PORT_UNSPECIFIED) {
    port = DefaultPortForScheme(scheme);
  }
  if (source_port == 80 && port == 443) {
    return PortMatchingResult::kMatchingUpgrade;
  }
  return PortMatchingResult::kNotMatching;
}

PortMatchingResult SourceAllowPort(const CSPSource& source, const GURL& url) {
  return SourceAllowPort(source, url.EffectiveIntPort(), url.GetScheme());
}

bool SourceAllowPath(const CSPSource& source, const std::string& path) {
  std::string path_decoded;
  if (!DecodePath(path, &path_decoded)) {
    return false;
  }

  if (source.path.empty() || (source.path == "/" && path_decoded.empty())) {
    return true;
  }

  // A path that ends with / is a directory, and any other a file.
  if (base::EndsWith(source.path, "/", base::CompareCase::SENSITIVE)) {
    return base::StartsWith(path_decoded, source.path,
                            base::CompareCase::SENSITIVE);
  }
  return source.path == path_decoded;
}

bool SourceAllowPath(const CSPSource& source,
                     const GURL& url,
                     bool has_followed_redirect) {
  if (has_followed_redirect) {
    return true;
  }
  return SourceAllowPath(source, url.GetPath());
}

bool RequiresUpgrade(PortMatchingResult result) {
  return result == PortMatchingResult::kMatchingUpgrade;
}

bool RequiresUpgrade(SchemeMatchingResult result) {
  return result == SchemeMatchingResult::kMatchingUpgrade;
}

bool CanUpgrade(PortMatchingResult result, CSPSourceContext context) {
  return (result == PortMatchingResult::kMatchingUpgrade ||
          result == PortMatchingResult::kMatchingWildcard) &&
         context == CSPSourceContext::kContentSecurityPolicy;
}

bool CanUpgrade(SchemeMatchingResult result, CSPSourceContext context) {
  return result == SchemeMatchingResult::kMatchingUpgrade &&
         context == CSPSourceContext::kContentSecurityPolicy;
}

}  // namespace

bool CSPSourceIsSchemeOnly(const CSPSource& source) {
  return !HasHost(source);
}

bool CheckCSPSource(const CSPSource& source,
                    const GURL& url,
                    const CSPSource& self_source,
                    CSPSourceContext context,
                    bool has_followed_redirect) {
  if (CSPSourceIsSchemeOnly(source)) {
    return SourceAllowScheme(source, url, self_source) !=
           SchemeMatchingResult::kNotMatching;
  }

  const PortMatchingResult port_result = SourceAllowPort(source, url);
  const SchemeMatchingResult scheme_result =
      SourceAllowScheme(source, url, self_source);
  if (RequiresUpgrade(scheme_result) && !CanUpgrade(port_result, context)) {
    return false;
  }
  if (RequiresUpgrade(port_result) && !CanUpgrade(scheme_result, context)) {
    return false;
  }
  return scheme_result != SchemeMatchingResult::kNotMatching &&
         SourceAllowHost(source, url) &&
         port_result != PortMatchingResult::kNotMatching &&
         SourceAllowPath(source, url, has_followed_redirect);
}

std::optional<CSPSource> CSPSourcesIntersect(const CSPSource& source_a,
                                             const CSPSource& source_b) {
  CSPSource result;
  if (MatchScheme(source_a.scheme, source_b.scheme) !=
      SchemeMatchingResult::kNotMatching) {
    result.scheme = source_b.scheme;
  } else if (MatchScheme(source_b.scheme, source_a.scheme) !=
             SchemeMatchingResult::kNotMatching) {
    result.scheme = source_a.scheme;
  } else {
    return std::nullopt;
  }

  if (CSPSourceIsSchemeOnly(source_a)) {
    CSPSource new_result = source_b;
    new_result.scheme = result.scheme;
    return new_result;
  }
  if (CSPSourceIsSchemeOnly(source_b)) {
    CSPSource new_result = source_a;
    new_result.scheme = result.scheme;
    return new_result;
  }

  const std::string host_a =
      base::StrCat({source_a.is_host_wildcard ? "*." : "", source_a.host});
  const std::string host_b =
      base::StrCat({source_b.is_host_wildcard ? "*." : "", source_b.host});
  if (SourceAllowHost(source_a, host_b)) {
    result.host = source_b.host;
    result.is_host_wildcard = source_b.is_host_wildcard;
  } else if (SourceAllowHost(source_b, host_a)) {
    result.host = source_a.host;
    result.is_host_wildcard = source_a.is_host_wildcard;
  } else {
    return std::nullopt;
  }

  if (source_b.is_port_wildcard) {
    result.port = source_a.port;
    result.is_port_wildcard = source_a.is_port_wildcard;
  } else if (source_a.is_port_wildcard) {
    result.port = source_b.port;
  } else if (SourceAllowPort(source_a, source_b.port, source_b.scheme) !=
                 PortMatchingResult::kNotMatching &&
             // A port that `source_a` names is stricter than one that
             // `source_b` leaves out.
             !(source_a.port != url::PORT_UNSPECIFIED &&
               source_b.port == url::PORT_UNSPECIFIED)) {
    result.port = source_b.port;
  } else if (SourceAllowPort(source_b, source_a.port, source_a.scheme) !=
             PortMatchingResult::kNotMatching) {
    result.port = source_a.port;
  } else {
    return std::nullopt;
  }

  if (SourceAllowPath(source_a, source_b.path)) {
    result.path = source_b.path;
  } else if (SourceAllowPath(source_b, source_a.path)) {
    result.path = source_a.path;
  } else {
    return std::nullopt;
  }

  return result;
}

bool CSPSourceSubsumes(const CSPSource& source_a, const CSPSource& source_b) {
  if (MatchScheme(source_a.scheme, source_b.scheme) ==
      SchemeMatchingResult::kNotMatching) {
    return false;
  }

  if (CSPSourceIsSchemeOnly(source_a)) {
    return true;
  }
  if (CSPSourceIsSchemeOnly(source_b)) {
    return false;
  }

  if (!SourceAllowHost(source_a,
                       base::StrCat({source_b.is_host_wildcard ? "*." : "",
                                     source_b.host}))) {
    return false;
  }

  if (source_b.is_port_wildcard && !source_a.is_port_wildcard) {
    return false;
  }
  if (SourceAllowPort(source_a, source_b.port, source_b.scheme) ==
      PortMatchingResult::kNotMatching) {
    return false;
  }

  return SourceAllowPath(source_a, source_b.path);
}

std::string ToString(const CSPSource& source) {
  if (CSPSourceIsSchemeOnly(source)) {
    return base::StrCat({source.scheme, ":"});
  }

  std::string text;
  if (!source.scheme.empty()) {
    base::StrAppend(&text, {source.scheme, "://"});
  }

  if (source.is_host_wildcard) {
    if (source.host.empty()) {
      text += "*";
    } else {
      base::StrAppend(&text, {"*.", source.host});
    }
  } else {
    text += source.host;
  }

  if (source.is_port_wildcard) {
    text += ":*";
  }
  if (source.port != url::PORT_UNSPECIFIED) {
    base::StrAppend(&text, {":", base::NumberToString(source.port)});
  }

  text += source.path;
  return text;
}

}  // namespace mitto::network
